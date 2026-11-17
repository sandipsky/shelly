#include "compositor/ipc/unix_socket.hpp"

#include "core/log.hpp"

#include <algorithm>
#include <giomm/unixsocketaddress.h>
#include <glibmm/bytes.h>
#include <glibmm/error.h>
#include <glibmm/main.h>

namespace shelly::compositor::ipc {

  namespace {

    constexpr log::Domain kLog{"compositor"};

    constexpr unsigned int kFirstRetryMs = 1000;
    constexpr unsigned int kLongestRetryMs = 30000;
    constexpr gsize kReadChunk = 4096;
    constexpr std::size_t kLongestReply = 16 * 1024 * 1024; // A reply larger than this is a runaway peer.

    // Everything one request needs, kept alive by the callbacks that share it.
    struct Pending {
      std::string payload;
      RequestOptions options;
      Reply done;
      std::string reply;
      Glib::RefPtr<Gio::SocketClient> client;
      Glib::RefPtr<Gio::SocketConnection> connection;
      Glib::RefPtr<Gio::Cancellable> cancellable;
      sigc::connection deadline;
      bool finished = false;

      void finish(std::optional<std::string> result) {
        if (finished) {
          return;
        }
        finished = true;
        deadline.disconnect();
        if (connection) {
          try {
            connection->close();
          } catch (const Glib::Error&) {
            // Already gone; nothing to do about it.
          }
        }
        Reply callback = std::move(done);
        callback(std::move(result));
      }
    };

    void read_reply(const std::shared_ptr<Pending>& pending) {
      pending->connection->get_input_stream()->read_bytes_async(
          kReadChunk,
          [pending](Glib::RefPtr<Gio::AsyncResult>& result) {
            Glib::RefPtr<Glib::Bytes> bytes;
            try {
              bytes = pending->connection->get_input_stream()->read_bytes_finish(result);
            } catch (const Glib::Error&) {
              pending->finish(std::nullopt);
              return;
            }
            gsize size = 0;
            const auto* data = bytes ? static_cast<const char*>(bytes->get_data(size)) : nullptr;
            if (size == 0) {
              // End of stream. For a one-line reply that never came, there is no answer.
              const bool complete = pending->options.reply_end == ReplyEnd::EndOfStream;
              pending->finish(complete ? std::optional<std::string>{pending->reply} : std::nullopt);
              return;
            }
            pending->reply.append(data, size);

            if (pending->options.reply_end == ReplyEnd::FirstLine) {
              if (const std::size_t end = pending->reply.find('\n'); end != std::string::npos) {
                pending->finish(pending->reply.substr(0, end));
                return;
              }
            }
            if (pending->reply.size() > kLongestReply) {
              pending->finish(std::nullopt);
              return;
            }
            read_reply(pending);
          },
          pending->cancellable
      );
    }

  } // namespace

  void request(const std::string& path, std::string payload, const RequestOptions& options, Reply done) {
    auto pending = std::make_shared<Pending>();
    pending->payload = std::move(payload);
    pending->options = options;
    pending->done = std::move(done);
    pending->client = Gio::SocketClient::create();
    pending->cancellable = Gio::Cancellable::create();

    // One deadline over connect, write and read together.
    pending->deadline = Glib::signal_timeout().connect(
        [pending] {
          pending->cancellable->cancel();
          pending->finish(std::nullopt);
          return false;
        },
        options.timeout_ms
    );

    pending->client->connect_async(
        Gio::UnixSocketAddress::create(path), pending->cancellable, [pending](Glib::RefPtr<Gio::AsyncResult>& result) {
          try {
            pending->connection = pending->client->connect_finish(result);
          } catch (const Glib::Error&) {
            pending->finish(std::nullopt);
            return;
          }
          if (pending->finished) {
            return; // The deadline passed while connecting.
          }
          pending->connection->get_output_stream()->write_all_async(
              pending->payload.data(), pending->payload.size(),
              [pending](Glib::RefPtr<Gio::AsyncResult>& write_result) {
                try {
                  gsize written = 0;
                  pending->connection->get_output_stream()->write_all_finish(write_result, written);
                  if (pending->options.half_close) {
                    pending->connection->get_socket()->shutdown(false, true);
                  }
                } catch (const Glib::Error&) {
                  pending->finish(std::nullopt);
                  return;
                }
                if (!pending->finished) {
                  read_reply(pending);
                }
              },
              pending->cancellable
          );
        }
    );
  }

  // ---- LineStream ------------------------------------------------------------------------------

  LineStream::LineStream(std::string path, std::string greeting)
      : path_(std::move(path)), greeting_(std::move(greeting)), retry_ms_(kFirstRetryMs),
        client_(Gio::SocketClient::create()), alive_(std::make_shared<bool>(true)) {}

  LineStream::~LineStream() {
    alive_.reset(); // Callbacks still in flight see this and do nothing.
    retry_timer_.disconnect();
    if (cancellable_) {
      cancellable_->cancel();
    }
    if (connection_) {
      try {
        connection_->close();
      } catch (const Glib::Error&) {
      }
    }
  }

  void LineStream::start() { connect(); }

  void LineStream::connect() {
    retry_timer_.disconnect();
    cancellable_ = Gio::Cancellable::create();
    const std::weak_ptr<bool> alive = alive_;

    client_->connect_async(
        Gio::UnixSocketAddress::create(path_), cancellable_, [this, alive](Glib::RefPtr<Gio::AsyncResult>& result) {
          if (alive.expired()) {
            return;
          }
          try {
            connection_ = client_->connect_finish(result);
          } catch (const Glib::Error& error) {
            lost(error.what());
            return;
          }
          lines_ = Gio::DataInputStream::create(connection_->get_input_stream());

          if (!greeting_.empty()) {
            try {
              gsize written = 0;
              // A few bytes into a fresh local socket: this cannot block.
              connection_->get_output_stream()->write_all(greeting_.data(), greeting_.size(), written);
            } catch (const Glib::Error& error) {
              lost(error.what());
              return;
            }
          }
          connected_ = true;
          kLog.debug("connected to {}", path_);
          signal_connection_changed_.emit(true);
          if (!alive.expired() && connected_) {
            read_next();
          }
        }
    );
  }

  void LineStream::read_next() {
    const std::weak_ptr<bool> alive = alive_;
    lines_->read_line_async(
        [this, alive](Glib::RefPtr<Gio::AsyncResult>& result) {
          if (alive.expired()) {
            return;
          }
          std::string line;
          bool got_line = false;
          try {
            got_line = lines_->read_line_finish(result, line);
          } catch (const Glib::Error& error) {
            lost(error.what());
            return;
          }
          if (!got_line) {
            lost("the compositor closed the connection");
            return;
          }
          retry_ms_ = kFirstRetryMs; // The connection works.
          if (!line.empty()) {
            signal_line_.emit(line);
          }
          if (!alive.expired() && connected_) {
            read_next();
          }
        },
        cancellable_
    );
  }

  void LineStream::lost(const std::string& reason) {
    const bool was_connected = connected_;
    connected_ = false;
    lines_.reset();
    if (connection_) {
      try {
        connection_->close();
      } catch (const Glib::Error&) {
      }
      connection_.reset();
    }

    if (was_connected) {
      kLog.warning("lost {} ({}); reconnecting", path_, reason);
    } else {
      // Said once: a compositor that is not there yet would otherwise fill the log.
      kLog.warning_once("connect:" + path_, "cannot connect to " + path_ + " (" + reason + "); retrying");
    }

    const std::weak_ptr<bool> alive = alive_;
    retry_timer_ = Glib::signal_timeout().connect(
        [this, alive] {
          if (!alive.expired()) {
            connect();
          }
          return false;
        },
        retry_ms_
    );
    retry_ms_ = std::min(retry_ms_ * 2, kLongestRetryMs);

    if (was_connected) {
      signal_connection_changed_.emit(false);
    }
  }

} // namespace shelly::compositor::ipc
