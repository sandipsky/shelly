#include "services/account_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <cerrno>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <pwd.h>
#include <unistd.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"accounts"};

    constexpr const char* kAccounts = "org.freedesktop.Accounts";
    constexpr const char* kAccountsPath = "/org/freedesktop/Accounts";
    constexpr const char* kUser = "org.freedesktop.Accounts.User";

    // The GECOS field's first part: the full name.
    std::string gecos_name() {
      passwd entry{};
      passwd* result = nullptr;
      std::vector<char> buffer(4096);
      while (true) {
        const int rc = getpwuid_r(getuid(), &entry, buffer.data(), buffer.size(), &result);
        if (rc == 0 && result != nullptr) {
          const std::string gecos = result->pw_gecos != nullptr ? result->pw_gecos : "";
          return gecos.substr(0, gecos.find(','));
        }
        if (rc != ERANGE || buffer.size() > (1U << 20)) {
          return {};
        }
        buffer.resize(buffer.size() * 2);
      }
    }

    // A photo scaled to cover `size` × `size` and cropped to it, or null.
    AccountService::Photo load_photo(const std::string& path, int size) {
      int width = 0;
      int height = 0;
      if (path.empty()
          || gdk_pixbuf_get_file_info(path.c_str(), &width, &height) == nullptr
          || width <= 0
          || height <= 0) {
        return nullptr;
      }
      GError* error = nullptr;
      GdkPixbuf* loaded = width < height ? gdk_pixbuf_new_from_file_at_scale(path.c_str(), size, -1, TRUE, &error)
                                         : gdk_pixbuf_new_from_file_at_scale(path.c_str(), -1, size, TRUE, &error);
      if (loaded == nullptr) {
        g_clear_error(&error);
        return nullptr;
      }
      GdkPixbuf* oriented = gdk_pixbuf_apply_embedded_orientation(loaded);
      g_object_unref(loaded);
      if (oriented == nullptr) {
        return nullptr;
      }
      const int w = gdk_pixbuf_get_width(oriented);
      const int h = gdk_pixbuf_get_height(oriented);
      const int side = std::min({w, h, size});
      GdkPixbuf* square = gdk_pixbuf_new_subpixbuf(oriented, (w - side) / 2, (h - side) / 2, side, side);
      GdkPixbuf* rgba = gdk_pixbuf_add_alpha(square, FALSE, 0, 0, 0);
      g_object_unref(square);
      g_object_unref(oriented);
      if (rgba == nullptr) {
        return nullptr;
      }
      auto image = std::make_shared<lock::Image>();
      image->width = side;
      image->height = side;
      image->rgba.resize(static_cast<std::size_t>(side) * static_cast<std::size_t>(side) * 4U);
      const int stride = gdk_pixbuf_get_rowstride(rgba);
      const guchar* pixels = gdk_pixbuf_read_pixels(rgba);
      for (int y = 0; y < side; ++y) {
        std::copy_n(
            pixels + static_cast<std::ptrdiff_t>(y) * stride, static_cast<std::size_t>(side) * 4U,
            image->rgba.begin() + static_cast<std::ptrdiff_t>(y) * side * 4
        );
      }
      g_object_unref(rgba);
      return image;
    }

  } // namespace

  AccountService::AccountService()
      : accounts_(G_BUS_TYPE_SYSTEM, kAccounts, kAccountsPath, kAccounts),
        login_(g_get_user_name() != nullptr ? g_get_user_name() : ""),
        home_(g_get_home_dir() != nullptr ? g_get_home_dir() : ""), worker_(std::make_unique<SerialWorker>()) {
    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    worker_->post([this, context, alive] {
      std::string name = gecos_name();
      post_to_main_context(context, [this, alive, name = std::move(name)] {
        if (alive.expired() || name == gecos_name_) {
          return;
        }
        gecos_name_ = name;
        signal_changed_.emit();
      });
    });

    accounts_.signal_changed().connect([this] {
      if (!accounts_.owned()) {
        user_.reset();
        signal_changed_.emit();
        return;
      }
      accounts_.call(
          "FindUserById", g_variant_new("(x)", static_cast<gint64>(getuid())),
          [this, alive = std::weak_ptr<int>{alive_}](dbus::Reply reply) {
            if (alive.expired()) {
              return;
            }
            if (!reply.ok() || !reply.reply) {
              kLog.debug("AccountsService does not know this user: {}", reply.error);
              return;
            }
            dbus::Variant path = dbus::own(g_variant_get_child_value(reply.reply.get(), 0));
            follow_user(dbus::as_string(path.get()));
          }
      );
    });
  }

  AccountService::~AccountService() {
    alive_.reset();
    user_.reset();
    worker_.reset();
  }

  void AccountService::follow_user(const std::string& path) {
    if (path.empty() || (user_ && user_->object_path() == path)) {
      return;
    }
    user_ = std::make_unique<dbus::Proxy>(G_BUS_TYPE_SYSTEM, kAccounts, path, kUser);
    user_->signal_changed().connect([this] { signal_changed_.emit(); });
    user_->signal_properties().connect([this](const std::vector<std::string>& names) {
      if (std::ranges::any_of(names, [](const std::string& name) {
            return name == "RealName" || name == "IconFile";
          })) {
        signal_changed_.emit();
      }
    });
  }

  std::string AccountService::display_name() const {
    if (user_ && user_->owned()) {
      std::string real = user_->get_string("RealName");
      if (!real.empty()) {
        return real;
      }
    }
    return gecos_name_.empty() ? login_ : gecos_name_;
  }

  std::vector<std::string> AccountService::photo_candidates() const {
    std::vector<std::string> out;
    if (user_ && user_->owned()) {
      std::string icon = user_->get_string("IconFile");
      if (!icon.empty()) {
        out.push_back(std::move(icon));
      }
    }
    if (!home_.empty()) {
      out.push_back(home_ + "/.face");
    }
    return out;
  }

  void AccountService::photo(int size, std::function<void(Photo)> done) {
    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    worker_->post([context, alive, size, candidates = photo_candidates(), done = std::move(done)]() mutable {
      Photo photo;
      for (const std::string& candidate : candidates) {
        photo = load_photo(candidate, size);
        if (photo) {
          break;
        }
      }
      post_to_main_context(context, [alive, photo = std::move(photo), done = std::move(done)] {
        if (!alive.expired()) {
          done(photo);
        }
      });
    });
  }

} // namespace shelly::services
