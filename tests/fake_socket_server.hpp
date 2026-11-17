#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace shelly::test {

  // A stand-in for a compositor's IPC socket, served from a thread of its own so the
  // code under test can do its asynchronous I/O on the GLib main loop as it would
  // against the real thing.
  //
  // Each connection sends one request. The handler decides the answer, and whether the
  // connection then stays open as an event stream that push() writes to.
  class FakeSocketServer {
  public:
    enum class RequestEnd {
      Newline,     // The request is one line (niri, Mango).
      EndOfStream, // The client half-closes after its request (Hyprland).
      None,        // The client sends nothing; the connection is a stream from the start.
    };

    struct Answer {
      std::string reply;      // Written back as it is.
      bool keep_open = false; // Stay open as an event stream.
    };

    using Handler = std::function<Answer(const std::string& request)>;

    FakeSocketServer(std::filesystem::path path, RequestEnd request_end, Handler handler);
    ~FakeSocketServer();
    FakeSocketServer(const FakeSocketServer&) = delete;
    FakeSocketServer& operator=(const FakeSocketServer&) = delete;

    // Writes one line (a newline is added) to every open stream.
    void push(const std::string& line);
    // Closes every open stream, as a compositor restart would.
    void drop_streams();

    [[nodiscard]] int streams_opened() const { return streams_opened_.load(); }
    [[nodiscard]] std::vector<std::string> requests() const;
    [[nodiscard]] bool received(const std::string& request) const;

  private:
    void serve();
    void handle(int fd);

    std::filesystem::path path_;
    RequestEnd request_end_;
    Handler handler_;
    int listen_fd_ = -1;
    std::atomic<bool> stopping_{false};
    std::atomic<int> streams_opened_{0};
    mutable std::mutex mutex_;
    std::vector<int> streams_;
    std::vector<std::string> requests_;
    std::vector<std::thread> workers_;
    std::thread acceptor_;
  };

} // namespace shelly::test
