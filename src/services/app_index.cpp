#include "services/app_index.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <string_view>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"apps"};

    std::string to_string(const char* text) { return text != nullptr ? std::string{text} : std::string{}; }

    // Runs on the worker thread.
    std::vector<AppEntry> scan() {
      std::vector<AppEntry> entries;
      // Hidden entries are left out by GIO. NoDisplay ones are kept: they are not for a
      // launcher, but a window of theirs still deserves its icon and name.
      GList* all = g_app_info_get_all();
      for (GList* item = all; item != nullptr; item = item->next) {
        auto* info = static_cast<GAppInfo*>(item->data);
        if (!G_IS_DESKTOP_APP_INFO(info)) {
          continue;
        }
        auto* desktop = G_DESKTOP_APP_INFO(info);

        AppEntry entry;
        entry.id = to_string(g_app_info_get_id(info));
        constexpr std::string_view kSuffix = ".desktop";
        if (entry.id.ends_with(kSuffix)) {
          entry.id.resize(entry.id.size() - kSuffix.size());
        }
        entry.name = to_string(g_app_info_get_name(info));
        char* icon = g_desktop_app_info_get_string(desktop, "Icon");
        entry.icon = to_string(icon);
        g_free(icon);
        entry.startup_wm_class = to_string(g_desktop_app_info_get_startup_wm_class(desktop));
        entry.exec = to_string(g_app_info_get_commandline(info));
        if (!entry.id.empty()) {
          entries.push_back(std::move(entry));
        }
      }
      g_list_free_full(all, g_object_unref);

      // By name, as the reference orders them: where two entries claim the same loose
      // key, the first by name keeps it.
      std::ranges::stable_sort(entries, {}, &AppEntry::name);
      return entries;
    }

  } // namespace

  AppIndex::AppIndex()
      : context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {
    // Emits "changed" in this thread's context when desktop files come or go.
    monitor_ = g_app_info_monitor_get();
    monitor_handler_ =
        g_signal_connect_swapped(monitor_, "changed", G_CALLBACK(+[](AppIndex* self) { self->rescan(); }), this);
    rescan();
  }

  AppIndex::~AppIndex() {
    if (monitor_ != nullptr) {
      g_signal_handler_disconnect(monitor_, monitor_handler_);
      g_object_unref(monitor_);
    }
    worker_.reset();
    alive_.reset();
    g_main_context_unref(context_);
  }

  void AppIndex::rescan() {
    worker_->post([this, context = context_, alive = std::weak_ptr<bool>{alive_}] {
      auto entries = std::make_shared<std::vector<AppEntry>>(scan());
      post_to_main_context(context, [this, alive, entries] {
        if (alive.expired() || *entries == entries_) {
          return;
        }
        entries_ = std::move(*entries);
        kLog.debug("{} desktop entries", entries_.size());
        signal_changed_.emit();
      });
    });
  }

} // namespace shelly::services
