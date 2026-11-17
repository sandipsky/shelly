#pragma once

#include <functional>
#include <giomm/cancellable.h>
#include <giomm/datainputstream.h>
#include <giomm/socketclient.h>
#include <giomm/socketconnection.h>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>

// Talking to a compositor's own IPC socket without ever blocking the main loop
// (NFR-01). Hyprland, niri and Mango all speak text over a Unix stream socket: one
// long-lived connection that pushes events, and short connections for commands.
namespace shelly::compositor::ipc {

  // How a reply ends.
  enum class ReplyEnd {
    EndOfStream, // The peer closes when it is done (Hyprland).
    FirstLine,   // One line; the connection may stay open (niri, Mango).
  };

  struct RequestOptions {
    ReplyEnd reply_end = ReplyEnd::EndOfStream;
    bool half_close = false;       // Shut the writing side after sending, as Hyprland expects.
    unsigned int timeout_ms = 500; // One deadline for connect, write and read together.
  };

  // Nothing when the request failed or timed out.
  using Reply = std::function<void(std::optional<std::string>)>;

  // One command on a connection of its own: connect, write `payload` exactly as given,
  // read the reply. `done` runs on the main loop, once, whatever happens.
  void request(const std::string& path, std::string payload, const RequestOptions& options, Reply done);

  // A connection that stays open and delivers the peer's output line by line.
  //
  // When the connection is lost, or cannot be made, it is tried again: after 1 second,
  // then doubling up to 30 seconds, and back to 1 second once a line has arrived
  // (ARCH-13). `greeting` is written after every connect: the subscription command of
  // compositors that need one; empty for those that just start talking.
  class LineStream {
  public:
    LineStream(std::string path, std::string greeting);
    ~LineStream();
    LineStream(const LineStream&) = delete;
    LineStream& operator=(const LineStream&) = delete;

    void start();

    [[nodiscard]] bool connected() const { return connected_; }

    [[nodiscard]] sigc::signal<void(const std::string&)>& signal_line() { return signal_line_; }
    // Emitted with true after a connect, with false after a loss.
    [[nodiscard]] sigc::signal<void(bool)>& signal_connection_changed() { return signal_connection_changed_; }

  private:
    void connect();
    void read_next();
    void lost(const std::string& reason);

    std::string path_;
    std::string greeting_;
    bool connected_ = false;
    unsigned int retry_ms_;

    Glib::RefPtr<Gio::SocketClient> client_;
    Glib::RefPtr<Gio::SocketConnection> connection_;
    Glib::RefPtr<Gio::DataInputStream> lines_;
    Glib::RefPtr<Gio::Cancellable> cancellable_;
    sigc::connection retry_timer_;
    std::shared_ptr<bool> alive_;

    sigc::signal<void(const std::string&)> signal_line_;
    sigc::signal<void(bool)> signal_connection_changed_;
  };

} // namespace shelly::compositor::ipc
