#include "fake_socket_server.hpp"

#include <algorithm>
#include <cstring>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace shelly::test {

  namespace {

    void write_all(int fd, const std::string& data) {
      std::size_t done = 0;
      while (done < data.size()) {
        const ssize_t written = ::send(fd, data.data() + done, data.size() - done, MSG_NOSIGNAL);
        if (written <= 0) {
          return;
        }
        done += static_cast<std::size_t>(written);
      }
    }

  } // namespace

  FakeSocketServer::FakeSocketServer(std::filesystem::path path, RequestEnd request_end, Handler handler)
      : path_(std::move(path)), request_end_(request_end), handler_(std::move(handler)) {
    listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string text = path_.string();
    if (listen_fd_ < 0 || text.size() >= sizeof(address.sun_path)) {
      throw std::runtime_error("cannot create the fake socket");
    }
    std::memcpy(address.sun_path, text.c_str(), text.size() + 1);
    std::filesystem::create_directories(path_.parent_path());
    if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0
        || ::listen(listen_fd_, 16) != 0) {
      throw std::runtime_error("cannot listen on the fake socket");
    }
    acceptor_ = std::thread{[this] { serve(); }};
  }

  FakeSocketServer::~FakeSocketServer() {
    stopping_ = true;
    acceptor_.join();
    drop_streams();
    for (std::thread& worker : workers_) {
      worker.join();
    }
    ::close(listen_fd_);
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
  }

  void FakeSocketServer::serve() {
    while (!stopping_) {
      pollfd entry{listen_fd_, POLLIN, 0};
      if (::poll(&entry, 1, 20) <= 0) {
        continue;
      }
      const int fd = ::accept4(listen_fd_, nullptr, nullptr, SOCK_CLOEXEC);
      if (fd < 0) {
        continue;
      }
      workers_.emplace_back([this, fd] { handle(fd); });
    }
  }

  void FakeSocketServer::handle(int fd) {
    std::string request;
    if (request_end_ != RequestEnd::None) {
      char buffer[4096];
      while (!stopping_) {
        pollfd entry{fd, POLLIN, 0};
        if (::poll(&entry, 1, 20) <= 0) {
          continue;
        }
        const ssize_t got = ::recv(fd, buffer, sizeof(buffer), 0);
        if (got <= 0) {
          break; // End of stream: the whole request is in.
        }
        request.append(buffer, static_cast<std::size_t>(got));
        if (request_end_ == RequestEnd::Newline && request.find('\n') != std::string::npos) {
          request.resize(request.find('\n'));
          break;
        }
      }
    }

    const Answer answer = handler_(request);
    {
      const std::lock_guard lock{mutex_};
      requests_.push_back(request);
    }
    write_all(fd, answer.reply);
    if (!answer.keep_open) {
      ::close(fd);
      return;
    }
    {
      const std::lock_guard lock{mutex_};
      streams_.push_back(fd);
    }
    ++streams_opened_;
  }

  void FakeSocketServer::push(const std::string& line) {
    const std::lock_guard lock{mutex_};
    for (const int fd : streams_) {
      write_all(fd, line + "\n");
    }
  }

  void FakeSocketServer::drop_streams() {
    const std::lock_guard lock{mutex_};
    for (const int fd : streams_) {
      ::shutdown(fd, SHUT_RDWR);
      ::close(fd);
    }
    streams_.clear();
  }

  std::vector<std::string> FakeSocketServer::requests() const {
    const std::lock_guard lock{mutex_};
    return requests_;
  }

  bool FakeSocketServer::received(const std::string& request) const {
    const std::lock_guard lock{mutex_};
    return std::ranges::find(requests_, request) != requests_.end();
  }

} // namespace shelly::test
