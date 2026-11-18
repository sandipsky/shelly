#include "core/config/writer.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <fstream>
#include <sstream>
#include <sys/file.h>
#include <sys/stat.h>
#include <toml++/toml.hpp>
#include <unistd.h>
#include <utility>

namespace shelly::config {

  namespace {

    namespace fs = std::filesystem;

    WriteResult failure(std::string message) { return WriteResult{false, std::move(message)}; }

    std::string errno_text(int error) { return std::strerror(error); }

    // Owns a file descriptor.
    class Fd {
    public:
      explicit Fd(int fd) : fd_(fd) {}
      ~Fd() { reset(); }
      Fd(const Fd&) = delete;
      Fd& operator=(const Fd&) = delete;

      [[nodiscard]] int get() const { return fd_; }
      [[nodiscard]] bool valid() const { return fd_ >= 0; }

      // Closes now and reports whether close() succeeded.
      bool reset() {
        if (fd_ < 0) {
          return true;
        }
        const int result = ::close(fd_);
        fd_ = -1;
        return result == 0;
      }

    private:
      int fd_;
    };

    // Removes the temporary file unless the rename happened.
    class TempFile {
    public:
      explicit TempFile(std::string path) : path_(std::move(path)) {}
      ~TempFile() {
        if (!path_.empty()) {
          ::unlink(path_.c_str());
        }
      }
      TempFile(const TempFile&) = delete;
      TempFile& operator=(const TempFile&) = delete;

      [[nodiscard]] const std::string& path() const { return path_; }
      void keep() { path_.clear(); }

    private:
      std::string path_;
    };

    bool write_all(int fd, std::string_view data) {
      while (!data.empty()) {
        const ssize_t written = ::write(fd, data.data(), data.size());
        if (written < 0) {
          if (errno == EINTR) {
            continue;
          }
          return false;
        }
        data.remove_prefix(static_cast<std::size_t>(written));
      }
      return true;
    }

    bool lock_exclusive(int fd) {
      while (::flock(fd, LOCK_EX) != 0) {
        if (errno != EINTR) {
          return false;
        }
      }
      return true;
    }

    // The table that holds the last segment of `key`, created on the way when `create` is set.
    toml::table* parent_table(toml::table& root, std::string_view& key, bool create) {
      toml::table* table = &root;
      while (true) {
        const std::size_t dot = key.find('.');
        if (dot == std::string_view::npos) {
          return table;
        }
        const std::string_view segment = key.substr(0, dot);
        toml::node* child = table->get(segment);
        if (child == nullptr || !child->is_table()) {
          if (!create) {
            return nullptr;
          }
          // A scalar where a table belongs cannot hold the setting: replace it.
          table->insert_or_assign(segment, toml::table{});
          child = table->get(segment);
        }
        table = child->as_table();
        key.remove_prefix(dot + 1);
      }
    }

    void assign(toml::table& root, std::string_view key, const Value& value) {
      struct Visitor {
        toml::table& parent;
        std::string_view leaf;

        void operator()(std::monostate) const { parent.erase(leaf); }
        void operator()(bool v) const { parent.insert_or_assign(leaf, v); }
        void operator()(std::int64_t v) const { parent.insert_or_assign(leaf, v); }
        void operator()(double v) const { parent.insert_or_assign(leaf, v); }
        void operator()(const std::string& v) const { parent.insert_or_assign(leaf, v); }
        void operator()(const StringList& v) const {
          toml::array array;
          for (const std::string& item : v) {
            array.push_back(item);
          }
          parent.insert_or_assign(leaf, std::move(array));
        }
      };
      toml::table* table = parent_table(root, key, true);
      std::visit(Visitor{*table, key}, value);
    }

    // Removes the key, then any tables that became empty because of it.
    void erase(toml::table& root, std::string_view key) {
      std::string_view leaf = key;
      toml::table* table = parent_table(root, leaf, false);
      if (table == nullptr) {
        return;
      }
      table->erase(leaf);

      while (true) {
        const std::size_t dot = key.rfind('.');
        if (dot == std::string_view::npos) {
          return;
        }
        key = key.substr(0, dot);
        std::string_view name = key;
        toml::table* parent = parent_table(root, name, false);
        if (parent == nullptr) {
          return;
        }
        const toml::node* node = parent->get(name);
        if (node == nullptr || !node->is_table() || !node->as_table()->empty()) {
          return;
        }
        parent->erase(name);
      }
    }

    // A config file reached through a symlink (dotfile managers do this) is written in
    // place: replacing the link itself would detach it from the user's repository.
    fs::path resolve_target(const fs::path& file) {
      std::error_code error;
      if (fs::is_symlink(file, error)) {
        const fs::path resolved = fs::canonical(file, error);
        if (!error) {
          return resolved;
        }
      }
      return file;
    }

  } // namespace

  WriteResult write_changes(const fs::path& file, std::span<const Change> changes) {
    if (changes.empty()) {
      return WriteResult{true, {}};
    }

    // Validate before touching the disk.
    std::vector<std::pair<std::string, std::optional<Value>>> checked;
    checked.reserve(changes.size());
    for (const Change& change : changes) {
      const Setting* setting = Schema::instance().find(change.key);
      if (setting == nullptr || setting->is_field()) {
        // A member of a family: one of its fields, or the whole table (only removed).
        const std::optional<MemberKey> member = Schema::instance().find_member(change.key);
        if (!member || (member->setting == nullptr && change.value)) {
          return failure(std::format("'{}' is not a config key", change.key));
        }
        setting = member->setting;
        if (setting == nullptr) {
          checked.emplace_back(change.key, std::nullopt);
          continue;
        }
      }
      if (!change.value) {
        checked.emplace_back(change.key, std::nullopt);
        continue;
      }
      Checked result = check_value(*setting, *change.value);
      if (result.outcome == Checked::Outcome::Rejected) {
        return failure(std::format("{}: {}", change.key, result.message));
      }
      checked.emplace_back(change.key, std::move(result.value));
    }

    const fs::path target = resolve_target(file);
    const fs::path directory = target.parent_path();

    std::error_code error;
    const bool created = fs::create_directories(directory, error);
    if (error) {
      return failure(std::format("cannot create {}: {}", directory.string(), error.message()));
    }
    if (created) {
      // The XDG base directory spec asks for 0700 on directories an application creates.
      fs::permissions(directory, fs::perms::owner_all, error);
    }

    // The lock is on the directory, not on the file: the rename below replaces the
    // file's inode, so a lock on the file itself would not exclude the next writer.
    const Fd lock{::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
    if (!lock.valid()) {
      return failure(std::format("cannot open {}: {}", directory.string(), errno_text(errno)));
    }
    if (!lock_exclusive(lock.get())) {
      return failure(std::format("cannot lock {}: {}", directory.string(), errno_text(errno)));
    }

    // Re-read under the lock, so a change the other process just made is kept.
    toml::table root;
    mode_t mode = S_IRUSR | S_IWUSR;
    {
      std::ifstream stream{target, std::ios::binary};
      if (stream) {
        std::ostringstream buffer;
        buffer << stream.rdbuf();
        try {
          root = toml::parse(buffer.str());
        } catch (const toml::parse_error& parse_error) {
          return failure(
              std::format(
                  "{} has a syntax error at line {}: {}. Fix it before changing settings.", target.string(),
                  parse_error.source().begin.line, parse_error.description()
              )
          );
        }
        struct stat info{};
        if (::stat(target.c_str(), &info) == 0) {
          mode = info.st_mode & 07777;
        }
      } else if (fs::exists(target, error)) {
        return failure(std::format("cannot read {}", target.string()));
      }
    }

    for (const auto& [key, value] : checked) {
      if (value && !std::holds_alternative<std::monostate>(*value)) {
        assign(root, key, *value);
      } else {
        erase(root, key);
      }
    }

    // Floats with six significant digits: a slider's 0.9 is written as 0.9, not as
    // 0.90000000000000002 (toml++ as packaged prints 17 digits otherwise). Six digits keep
    // every float Shelly has: opacities, and coordinates to about 10 m.
    std::ostringstream serialized;
    serialized
        << toml::toml_formatter{root, toml::toml_formatter::default_flags | toml::format_flags::relaxed_float_precision}
        << '\n';
    const std::string text = serialized.str();

    // Same directory as the target, so the rename stays on one filesystem and is atomic.
    std::string temp_path = (directory / ".config.toml.XXXXXX").string();
    Fd temp_fd{::mkstemp(temp_path.data())};
    if (!temp_fd.valid()) {
      return failure(std::format("cannot create a temporary file in {}: {}", directory.string(), errno_text(errno)));
    }
    TempFile temp{temp_path};

    if (!write_all(temp_fd.get(), text) || ::fchmod(temp_fd.get(), mode) != 0 || ::fsync(temp_fd.get()) != 0) {
      return failure(std::format("cannot write {}: {}", temp.path(), errno_text(errno)));
    }
    if (!temp_fd.reset()) {
      return failure(std::format("cannot write {}: {}", temp.path(), errno_text(errno)));
    }
    if (::rename(temp.path().c_str(), target.c_str()) != 0) {
      return failure(std::format("cannot replace {}: {}", target.string(), errno_text(errno)));
    }
    temp.keep();

    // Make the rename itself durable. Failure here is not worth reporting: the new
    // file is in place and readable.
    (void)::fsync(lock.get());

    return WriteResult{true, {}};
  }

} // namespace shelly::config
