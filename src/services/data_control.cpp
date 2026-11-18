#include "services/data_control.hpp"

#include "core/log.hpp"
#include "ext-data-control-v1-client-protocol.h"
#include "wlr-data-control-unstable-v1-client-protocol.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <glib-unix.h>
#include <glib.h>
#include <pthread.h>
#include <unistd.h>
#include <wayland-client.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"clipboard"};

    // ---- The two protocols ------------------------------------------------------------------
    //
    // ext-data-control-v1 is wlr-data-control-unstable-v1 standardised: the same requests
    // and events under other names. One template drives both.

    struct ExtProtocol {
      using Manager = ext_data_control_manager_v1;
      using Device = ext_data_control_device_v1;
      using Source = ext_data_control_source_v1;
      using Offer = ext_data_control_offer_v1;
      using DeviceListener = ext_data_control_device_v1_listener;
      using SourceListener = ext_data_control_source_v1_listener;
      using OfferListener = ext_data_control_offer_v1_listener;
      static constexpr const char* kName = "ext-data-control-v1";
      static const wl_interface* manager_interface() { return &ext_data_control_manager_v1_interface; }
      static constexpr std::uint32_t kVersion = 1;

      static Device* get_device(Manager* manager, wl_seat* seat) {
        return ext_data_control_manager_v1_get_data_device(manager, seat);
      }
      static Source* create_source(Manager* manager) { return ext_data_control_manager_v1_create_data_source(manager); }
      static void destroy(Manager* manager) { ext_data_control_manager_v1_destroy(manager); }
      static void listen(Device* device, const DeviceListener* listener, void* data) {
        ext_data_control_device_v1_add_listener(device, listener, data);
      }
      static void set_selection(Device* device, Source* source) {
        ext_data_control_device_v1_set_selection(device, source);
      }
      static void destroy(Device* device) { ext_data_control_device_v1_destroy(device); }
      static void listen(Source* source, const SourceListener* listener, void* data) {
        ext_data_control_source_v1_add_listener(source, listener, data);
      }
      static void offer(Source* source, const char* mime_type) { ext_data_control_source_v1_offer(source, mime_type); }
      static void destroy(Source* source) { ext_data_control_source_v1_destroy(source); }
      static void listen(Offer* offer, const OfferListener* listener, void* data) {
        ext_data_control_offer_v1_add_listener(offer, listener, data);
      }
      static void receive(Offer* offer, const char* mime_type, int fd) {
        ext_data_control_offer_v1_receive(offer, mime_type, fd);
      }
      static void destroy(Offer* offer) { ext_data_control_offer_v1_destroy(offer); }
    };

    struct WlrProtocol {
      using Manager = zwlr_data_control_manager_v1;
      using Device = zwlr_data_control_device_v1;
      using Source = zwlr_data_control_source_v1;
      using Offer = zwlr_data_control_offer_v1;
      using DeviceListener = zwlr_data_control_device_v1_listener;
      using SourceListener = zwlr_data_control_source_v1_listener;
      using OfferListener = zwlr_data_control_offer_v1_listener;
      static constexpr const char* kName = "wlr-data-control-unstable-v1";
      static const wl_interface* manager_interface() { return &zwlr_data_control_manager_v1_interface; }
      // Version 2 adds the primary selection, which Shelly does not keep (docs/parity/clipboard.md).
      static constexpr std::uint32_t kVersion = 1;

      static Device* get_device(Manager* manager, wl_seat* seat) {
        return zwlr_data_control_manager_v1_get_data_device(manager, seat);
      }
      static Source* create_source(Manager* manager) {
        return zwlr_data_control_manager_v1_create_data_source(manager);
      }
      static void destroy(Manager* manager) { zwlr_data_control_manager_v1_destroy(manager); }
      static void listen(Device* device, const DeviceListener* listener, void* data) {
        zwlr_data_control_device_v1_add_listener(device, listener, data);
      }
      static void set_selection(Device* device, Source* source) {
        zwlr_data_control_device_v1_set_selection(device, source);
      }
      static void destroy(Device* device) { zwlr_data_control_device_v1_destroy(device); }
      static void listen(Source* source, const SourceListener* listener, void* data) {
        zwlr_data_control_source_v1_add_listener(source, listener, data);
      }
      static void offer(Source* source, const char* mime_type) { zwlr_data_control_source_v1_offer(source, mime_type); }
      static void destroy(Source* source) { zwlr_data_control_source_v1_destroy(source); }
      static void listen(Offer* offer, const OfferListener* listener, void* data) {
        zwlr_data_control_offer_v1_add_listener(offer, listener, data);
      }
      static void receive(Offer* offer, const char* mime_type, int fd) {
        zwlr_data_control_offer_v1_receive(offer, mime_type, fd);
      }
      static void destroy(Offer* offer) { zwlr_data_control_offer_v1_destroy(offer); }
    };

    // What the protocol-specific half reports to the shared half.
    struct Events {
      virtual ~Events() = default;
      virtual void on_selection(std::optional<std::vector<std::string>> mime_types, bool own) = 0;
      virtual void on_device_gone() = 0;
    };

    // One bound manager and its device, for one protocol.
    class Binding {
    public:
      virtual ~Binding() = default;
      [[nodiscard]] virtual bool ready() const = 0;
      // Asks the current selection's owner to write it as `mime_type` into `fd`.
      virtual bool receive(const std::string& mime_type, int fd) = 0;
      // Becomes the selection's owner. `serve` writes the data for a MIME type into an fd.
      virtual bool set_selection(const std::vector<std::string>& mime_types, std::function<void(int)> serve) = 0;
    };

    template <typename P> class BindingFor final : public Binding {
    public:
      BindingFor(typename P::Manager* manager, wl_seat* seat, Events& events) : manager_(manager), events_(events) {
        static constexpr typename P::DeviceListener kDevice = {
            .data_offer = &BindingFor::on_data_offer,
            .selection = &BindingFor::on_selection,
            .finished = &BindingFor::on_finished,
            .primary_selection = &BindingFor::on_primary_selection,
        };
        if (seat != nullptr) {
          device_ = P::get_device(manager_, seat);
          P::listen(device_, &kDevice, this);
        }
      }

      ~BindingFor() override {
        drop_offers();
        drop_source();
        if (device_ != nullptr) {
          P::destroy(device_);
        }
        P::destroy(manager_);
      }

      BindingFor(const BindingFor&) = delete;
      BindingFor& operator=(const BindingFor&) = delete;

      [[nodiscard]] bool ready() const override { return device_ != nullptr; }

      bool receive(const std::string& mime_type, int fd) override {
        if (current_ == nullptr) {
          return false;
        }
        P::receive(current_->proxy, mime_type.c_str(), fd);
        return true;
      }

      bool set_selection(const std::vector<std::string>& mime_types, std::function<void(int)> serve) override {
        if (device_ == nullptr) {
          return false;
        }
        static constexpr typename P::SourceListener kSource = {
            .send = &BindingFor::on_send,
            .cancelled = &BindingFor::on_cancelled,
        };
        drop_source();
        source_ = P::create_source(manager_);
        serve_ = std::move(serve);
        P::listen(source_, &kSource, this);
        for (const std::string& mime_type : mime_types) {
          P::offer(source_, mime_type.c_str());
        }
        P::set_selection(device_, source_);
        return true;
      }

    private:
      struct OfferState {
        BindingFor* owner = nullptr;
        typename P::Offer* proxy = nullptr;
        std::vector<std::string> mime_types;
      };

      OfferState* find(typename P::Offer* proxy) {
        for (const std::unique_ptr<OfferState>& offer : offers_) {
          if (offer->proxy == proxy) {
            return offer.get();
          }
        }
        return nullptr;
      }

      void destroy_offer(typename P::Offer* proxy) {
        if (proxy == nullptr) {
          return;
        }
        if (current_ != nullptr && current_->proxy == proxy) {
          current_ = nullptr;
        }
        std::erase_if(offers_, [proxy](const std::unique_ptr<OfferState>& offer) {
          if (offer->proxy != proxy) {
            return false;
          }
          P::destroy(offer->proxy);
          return true;
        });
      }

      void drop_offers() {
        current_ = nullptr;
        for (const std::unique_ptr<OfferState>& offer : offers_) {
          P::destroy(offer->proxy);
        }
        offers_.clear();
      }

      void drop_source() {
        if (source_ != nullptr) {
          P::destroy(source_);
          source_ = nullptr;
        }
        serve_ = {};
      }

      static void on_offer_mime(void* data, typename P::Offer*, const char* mime_type) {
        auto* offer = static_cast<OfferState*>(data);
        if (mime_type != nullptr) {
          offer->mime_types.emplace_back(mime_type);
        }
      }

      static void on_data_offer(void* data, typename P::Device*, typename P::Offer* proxy) {
        static constexpr typename P::OfferListener kOffer = {.offer = &BindingFor::on_offer_mime};
        auto* self = static_cast<BindingFor*>(data);
        auto offer = std::make_unique<OfferState>();
        offer->owner = self;
        offer->proxy = proxy;
        P::listen(proxy, &kOffer, offer.get());
        self->offers_.push_back(std::move(offer));
      }

      static void on_selection(void* data, typename P::Device*, typename P::Offer* proxy) {
        auto* self = static_cast<BindingFor*>(data);
        // The previous selection's offer is done with; so is any offer announced but
        // never made the selection.
        typename P::Offer* previous = self->current_ != nullptr ? self->current_->proxy : nullptr;
        if (previous != proxy) {
          self->destroy_offer(previous);
        }
        self->current_ = proxy != nullptr ? self->find(proxy) : nullptr;
        if (self->current_ == nullptr) {
          self->events_.on_selection(std::nullopt, false);
          return;
        }
        // While Shelly's own source has not been cancelled, the selection is Shelly's.
        self->events_.on_selection(self->current_->mime_types, self->source_ != nullptr);
      }

      static void on_primary_selection(void* data, typename P::Device*, typename P::Offer* proxy) {
        // The primary selection is not kept (docs/parity/clipboard.md).
        auto* self = static_cast<BindingFor*>(data);
        if (self->current_ == nullptr || self->current_->proxy != proxy) {
          self->destroy_offer(proxy);
        }
      }

      static void on_finished(void* data, typename P::Device*) {
        auto* self = static_cast<BindingFor*>(data);
        self->drop_offers();
        P::destroy(self->device_);
        self->device_ = nullptr;
        self->events_.on_device_gone();
      }

      static void on_send(void* data, typename P::Source*, const char*, std::int32_t fd) {
        auto* self = static_cast<BindingFor*>(data);
        if (self->serve_) {
          self->serve_(fd);
        } else {
          close(fd);
        }
      }

      static void on_cancelled(void* data, typename P::Source* source) {
        auto* self = static_cast<BindingFor*>(data);
        if (self->source_ == source) {
          self->drop_source();
        } else {
          P::destroy(source);
        }
      }

      typename P::Manager* manager_;
      Events& events_;
      typename P::Device* device_ = nullptr;
      std::vector<std::unique_ptr<OfferState>> offers_;
      OfferState* current_ = nullptr;
      typename P::Source* source_ = nullptr;
      std::function<void(int)> serve_;
    };

    void set_nonblocking(int fd) {
      const int flags = fcntl(fd, F_GETFL);
      if (flags >= 0) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
      }
    }

    // write() into a pipe whose reader has gone raises SIGPIPE, which would end the shell.
    // Ignoring it for the whole process would also hand that to every application the
    // launcher starts, so it is held back for this one call and a pending one is taken.
    ssize_t write_without_sigpipe(int fd, const char* data, std::size_t size) {
      sigset_t pipe_only;
      sigset_t previous;
      sigemptyset(&pipe_only);
      sigaddset(&pipe_only, SIGPIPE);
      pthread_sigmask(SIG_BLOCK, &pipe_only, &previous);
      const ssize_t sent = ::write(fd, data, size);
      const int saved = errno;
      if (sent < 0 && saved == EPIPE) {
        const timespec zero{};
        sigtimedwait(&pipe_only, nullptr, &zero);
      }
      pthread_sigmask(SIG_SETMASK, &previous, nullptr);
      errno = saved;
      return sent;
    }

  } // namespace

  // ---- The shared half ---------------------------------------------------------------------

  class DataControl::Impl final : public Events {
  public:
    Impl(DataControl& owner, wl_display* display, wl_seat* seat) : owner_(owner), display_(display), seat_(seat) {
      if (display_ == nullptr) {
        return;
      }
      static constexpr wl_registry_listener kRegistry = {
          .global = &Impl::on_global,
          .global_remove = &Impl::on_global_remove,
      };
      registry_ = wl_display_get_registry(display_);
      wl_registry_add_listener(registry_, &kRegistry, this);
      // The choice between the two protocols waits for the compositor's first list of
      // globals: switching from one to the other later would leave the first device's
      // offers, already on their way, without an owner.
      static constexpr wl_callback_listener kSync = {.done = &Impl::on_initial_globals};
      sync_ = wl_display_sync(display_);
      wl_callback_add_listener(sync_, &kSync, this);
    }

    ~Impl() override {
      // Nothing is reported once the owner goes.
      while (!transfers_.empty()) {
        transfers_.back()->done = {};
        transfers_.back()->finish(false);
      }
      binding_.reset();
      if (sync_ != nullptr) {
        wl_callback_destroy(sync_);
      }
      if (registry_ != nullptr) {
        wl_registry_destroy(registry_);
      }
      if (display_ != nullptr) {
        wl_display_flush(display_);
      }
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    [[nodiscard]] bool available() const { return binding_ && binding_->ready(); }

    void read(
        std::uint64_t serial, const std::string& mime_type, std::size_t max_bytes, unsigned int timeout_ms,
        std::function<void(std::optional<std::string>)> done
    ) {
      int fds[2] = {-1, -1};
      if (serial != serial_ || !available() || pipe2(fds, O_CLOEXEC) != 0) {
        done(std::nullopt);
        return;
      }
      if (!binding_->receive(mime_type, fds[1])) {
        close(fds[0]);
        close(fds[1]);
        done(std::nullopt);
        return;
      }
      // Our copy of the write end goes, so the read sees the end when the owner closes its.
      close(fds[1]);
      wl_display_flush(display_);
      set_nonblocking(fds[0]);
      start(Transfer::read(this, fds[0], max_bytes, timeout_ms, std::move(done)));
    }

    bool set_selection(std::vector<std::string> mime_types, std::string data) {
      if (!available() || mime_types.empty()) {
        return false;
      }
      auto bytes = std::make_shared<const std::string>(std::move(data));
      const bool ok = binding_->set_selection(mime_types, [this, bytes](int fd) {
        set_nonblocking(fd);
        start(Transfer::write(this, fd, bytes));
      });
      wl_display_flush(display_);
      return ok;
    }

    void on_selection(std::optional<std::vector<std::string>> mime_types, bool own) override {
      ++serial_;
      if (!mime_types) {
        owner_.signal_selection_.emit(std::nullopt);
        return;
      }
      owner_.signal_selection_.emit(Offer{serial_, std::move(*mime_types), own});
    }

    void on_device_gone() override {
      kLog.debug("the clipboard device went away");
      owner_.signal_availability_.emit();
    }

  private:
    // One read or write through a pipe, on the main loop.
    struct Transfer {
      Impl* owner = nullptr;
      int fd = -1;
      bool reading = true;
      std::string buffer;                       // What was read.
      std::shared_ptr<const std::string> bytes; // What to write.
      std::size_t offset = 0;
      std::size_t max_bytes = 0;
      guint watch = 0;
      guint timer = 0;
      std::function<void(std::optional<std::string>)> done;

      static std::unique_ptr<Transfer> read(
          Impl* owner, int fd, std::size_t max_bytes, unsigned int timeout_ms,
          std::function<void(std::optional<std::string>)> done
      ) {
        auto transfer = std::make_unique<Transfer>();
        transfer->owner = owner;
        transfer->fd = fd;
        transfer->max_bytes = max_bytes;
        transfer->done = std::move(done);
        transfer->watch = g_unix_fd_add(
            fd, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR), &Transfer::on_readable, transfer.get()
        );
        transfer->timer = g_timeout_add(timeout_ms, &Transfer::on_timeout, transfer.get());
        return transfer;
      }

      static std::unique_ptr<Transfer> write(Impl* owner, int fd, std::shared_ptr<const std::string> bytes) {
        auto transfer = std::make_unique<Transfer>();
        transfer->owner = owner;
        transfer->fd = fd;
        transfer->reading = false;
        transfer->bytes = std::move(bytes);
        transfer->watch = g_unix_fd_add(
            fd, static_cast<GIOCondition>(G_IO_OUT | G_IO_HUP | G_IO_ERR), &Transfer::on_writable, transfer.get()
        );
        // A reader that never reads would keep the pipe open for ever.
        transfer->timer = g_timeout_add(kWriteTimeoutMs, &Transfer::on_timeout, transfer.get());
        return transfer;
      }

      static constexpr unsigned int kWriteTimeoutMs = 5000;

      static gboolean on_readable(int, GIOCondition, gpointer data) {
        auto* self = static_cast<Transfer*>(data);
        char chunk[65536];
        for (;;) {
          const ssize_t got = ::read(self->fd, chunk, sizeof chunk);
          if (got > 0) {
            self->buffer.append(chunk, static_cast<std::size_t>(got));
            if (self->buffer.size() > self->max_bytes) {
              kLog.debug("a selection larger than {} bytes is not kept", self->max_bytes);
              self->watch = 0;
              self->finish(false);
              return G_SOURCE_REMOVE;
            }
            continue;
          }
          if (got == 0) {
            self->watch = 0;
            self->finish(true);
            return G_SOURCE_REMOVE;
          }
          if (errno == EINTR) {
            continue;
          }
          if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return G_SOURCE_CONTINUE;
          }
          self->watch = 0;
          self->finish(false);
          return G_SOURCE_REMOVE;
        }
      }

      static gboolean on_writable(int, GIOCondition condition, gpointer data) {
        auto* self = static_cast<Transfer*>(data);
        if ((condition & (G_IO_HUP | G_IO_ERR)) != 0 && (condition & G_IO_OUT) == 0) {
          self->watch = 0;
          self->finish(false);
          return G_SOURCE_REMOVE;
        }
        while (self->offset < self->bytes->size()) {
          const ssize_t sent =
              write_without_sigpipe(self->fd, self->bytes->data() + self->offset, self->bytes->size() - self->offset);
          if (sent > 0) {
            self->offset += static_cast<std::size_t>(sent);
            continue;
          }
          if (sent < 0 && errno == EINTR) {
            continue;
          }
          if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return G_SOURCE_CONTINUE;
          }
          self->watch = 0;
          self->finish(false);
          return G_SOURCE_REMOVE;
        }
        self->watch = 0;
        self->finish(true);
        return G_SOURCE_REMOVE;
      }

      static gboolean on_timeout(gpointer data) {
        auto* self = static_cast<Transfer*>(data);
        kLog.debug("a clipboard transfer timed out");
        self->timer = 0;
        self->finish(false);
        return G_SOURCE_REMOVE;
      }

      // Ends the transfer, reports a read, and deletes this object.
      void finish(bool ok) {
        if (watch != 0) {
          g_source_remove(watch);
          watch = 0;
        }
        if (timer != 0) {
          g_source_remove(timer);
          timer = 0;
        }
        if (fd >= 0) {
          close(fd);
          fd = -1;
        }
        std::function<void(std::optional<std::string>)> report = std::move(done);
        std::optional<std::string> result =
            ok && reading ? std::optional<std::string>{std::move(buffer)} : std::nullopt;
        owner->forget(this); // Deletes this.
        if (report) {
          report(std::move(result));
        }
      }
    };

    void start(std::unique_ptr<Transfer> transfer) { transfers_.push_back(std::move(transfer)); }

    // Destroys a transfer that has finished.
    void forget(Transfer* transfer) {
      std::erase_if(transfers_, [transfer](const std::unique_ptr<Transfer>& owned) { return owned.get() == transfer; });
    }

    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t) {
      auto* self = static_cast<Impl*>(data);
      if (std::strcmp(interface, ExtProtocol::manager_interface()->name) == 0) {
        self->ext_name_ = name;
      } else if (std::strcmp(interface, WlrProtocol::manager_interface()->name) == 0) {
        self->wlr_name_ = name;
      } else {
        return;
      }
      // A manager announced after start-up is taken when none is bound yet.
      if (self->sync_ == nullptr && !self->binding_) {
        self->choose();
      }
    }

    static void on_initial_globals(void* data, wl_callback* callback, std::uint32_t) {
      auto* self = static_cast<Impl*>(data);
      wl_callback_destroy(callback);
      self->sync_ = nullptr;
      self->choose();
    }

    // The standard protocol where the compositor has it, else the wlroots one.
    void choose() {
      if (ext_name_ != 0) {
        bind<ExtProtocol>(registry_, ext_name_);
      } else if (wlr_name_ != 0) {
        bind<WlrProtocol>(registry_, wlr_name_);
      }
    }

    static void on_global_remove(void* data, wl_registry*, std::uint32_t name) {
      auto* self = static_cast<Impl*>(data);
      if (name == self->ext_name_) {
        self->ext_name_ = 0;
      }
      if (name == self->wlr_name_) {
        self->wlr_name_ = 0;
      }
      if (self->binding_ && name == self->manager_name_) {
        self->binding_.reset();
        self->owner_.signal_availability_.emit();
      }
    }

    template <typename P> void bind(wl_registry* registry, std::uint32_t name) {
      binding_.reset();
      auto* manager =
          static_cast<typename P::Manager*>(wl_registry_bind(registry, name, P::manager_interface(), P::kVersion));
      manager_name_ = name;
      binding_ = std::make_unique<BindingFor<P>>(manager, seat_, *this);
      kLog.debug("clipboard through {}", P::kName);
      owner_.signal_availability_.emit();
    }

    DataControl& owner_;
    wl_display* display_ = nullptr;
    wl_seat* seat_ = nullptr;
    wl_registry* registry_ = nullptr;
    wl_callback* sync_ = nullptr;
    std::uint32_t ext_name_ = 0;
    std::uint32_t wlr_name_ = 0;
    std::uint32_t manager_name_ = 0;
    std::unique_ptr<Binding> binding_;
    std::uint64_t serial_ = 0;
    std::vector<std::unique_ptr<Transfer>> transfers_;
  };

  DataControl::DataControl(wl_display* display, wl_seat* seat) : impl_(std::make_unique<Impl>(*this, display, seat)) {}

  DataControl::~DataControl() = default;

  bool DataControl::available() const { return impl_->available(); }

  void DataControl::read(
      std::uint64_t serial, const std::string& mime_type, std::size_t max_bytes, unsigned int timeout_ms,
      std::function<void(std::optional<std::string>)> done
  ) {
    impl_->read(serial, mime_type, max_bytes, timeout_ms, std::move(done));
  }

  bool DataControl::set_selection(std::vector<std::string> mime_types, std::string data) {
    return impl_->set_selection(std::move(mime_types), std::move(data));
  }

} // namespace shelly::services
