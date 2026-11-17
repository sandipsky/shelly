#include "services/http_client.hpp"

#include "core/log.hpp"
#include "shelly_build_config.hpp"

#include <format>
#include <libsoup/soup.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"http"};

    // As the reference: 10 s to connect and per read, 30 s for the whole request.
    constexpr guint kTimeoutSeconds = 10;
    constexpr guint kTotalSeconds = 30;

    struct Pending {
      SoupMessage* message;
      std::function<void(HttpClient::Response)> done;
      GCancellable* cancellable;
    };

  } // namespace

  HttpClient::Request::Request() : cancellable_(g_cancellable_new()) {}

  HttpClient::Request::~Request() {
    if (timeout_ != 0) {
      g_source_remove(timeout_);
    }
    g_cancellable_cancel(cancellable_);
    g_object_unref(cancellable_);
  }

  HttpClient::HttpClient()
      // A User-Agent of Shelly's own (REF-22); no other headers.
      : session_(soup_session_new_with_options(
            "user-agent", std::format("shelly/{}", SHELLY_VERSION).c_str(), "timeout", kTimeoutSeconds, nullptr
        )) {}

  HttpClient::~HttpClient() { g_object_unref(session_); }

  std::unique_ptr<HttpClient::Request> HttpClient::get(const std::string& url, std::function<void(Response)> done) {
    auto request = std::unique_ptr<Request>(new Request());
    SoupMessage* message = soup_message_new("GET", url.c_str());
    if (message == nullptr) {
      kLog.warning("not a URL: {}", url);
      return request;
    }
    kLog.debug("GET {}", url);

    // libsoup has no overall deadline: cancel after it, marked as a timeout. The source
    // is removed by the Request's destructor, so it never outlives the Request.
    request->timeout_ = g_timeout_add_seconds_once(
        kTotalSeconds,
        [](gpointer data) {
          auto* owner = static_cast<Request*>(data);
          owner->timeout_ = 0;
          g_object_set_data(G_OBJECT(owner->cancellable_), "shelly-timed-out", GINT_TO_POINTER(1));
          g_cancellable_cancel(owner->cancellable_);
        },
        request.get()
    );

    auto* pending = new Pending{message, std::move(done), G_CANCELLABLE(g_object_ref(request->cancellable_))};
    soup_session_send_and_read_async(
        session_, message, G_PRIORITY_DEFAULT, request->cancellable_,
        [](GObject* source, GAsyncResult* result, gpointer data) {
          std::unique_ptr<Pending> call{static_cast<Pending*>(data)};
          GError* error = nullptr;
          GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), result, &error);
          const bool cancelled = error != nullptr && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
          const bool timed_out =
              cancelled && g_object_get_data(G_OBJECT(call->cancellable), "shelly-timed-out") != nullptr;

          Response response;
          response.status = static_cast<int>(soup_message_get_status(call->message));
          if (bytes != nullptr) {
            gsize size = 0;
            const auto* body = static_cast<const char*>(g_bytes_get_data(bytes, &size));
            response.body.assign(body != nullptr ? body : "", size);
            g_bytes_unref(bytes);
          }
          if (timed_out) {
            response.error = "no answer within 30 seconds";
          } else if (error != nullptr) {
            response.error = error->message;
          } else if (response.status < 200 || response.status > 299) {
            response.error = std::format("HTTP {}", response.status);
          }
          g_clear_error(&error);
          g_object_unref(call->message);
          g_object_unref(call->cancellable);
          // Cancelled by its owner (gone, or starting over): nobody to tell.
          if (cancelled && !timed_out) {
            return;
          }
          if (call->done) {
            call->done(std::move(response));
          }
        },
        pending
    );
    return request;
  }

} // namespace shelly::services
