#pragma once

#include <functional>
#include <memory>
#include <string>

using SoupSession = struct _SoupSession;
using GCancellable = struct _GCancellable;

namespace shelly::services {

  // HTTP GET for the only network traffic Shelly makes: Open-Meteo's forecast and its
  // place search (NFR-05, REF-20). libsoup 3 on the main loop (D2): nothing blocks
  // (NFR-01), and nothing is written to disk on the way.
  class HttpClient {
  public:
    struct Response {
      int status = 0; // HTTP status; 0 when no answer came.
      std::string body;
      std::string error; // Empty on success.

      [[nodiscard]] bool ok() const { return error.empty(); }
    };

    // One request in flight. Destroying it cancels the request: `done` is not called then.
    class Request {
    public:
      ~Request();
      Request(const Request&) = delete;
      Request& operator=(const Request&) = delete;

    private:
      friend class HttpClient;
      Request();
      GCancellable* cancellable_;
      unsigned int timeout_ = 0;
    };

    HttpClient();
    ~HttpClient();
    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    // GETs `url`. Any status outside 200 to 299 is a failure; so is no answer within 30
    // seconds. `done` runs on the main loop.
    [[nodiscard]] std::unique_ptr<Request> get(const std::string& url, std::function<void(Response)> done);

  private:
    SoupSession* session_;
  };

} // namespace shelly::services
