#include "services/app_index.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <cstring>
#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <string_view>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"apps"};

    std::string to_string(const char* text) { return text != nullptr ? std::string{text} : std::string{}; }

    struct Scan {
      std::vector<AppEntry> entries;
      std::vector<LaunchableApp> launchable;
    };

    std::string join(const char* const* items) {
      std::string out;
      for (const char* const* item = items; item != nullptr && *item != nullptr; ++item) {
        out += *item;
        out += ';';
      }
      return out;
    }

    // What the launcher needs of one entry that is shown in menus. GIO decodes Exec; the
    // reference's launch rules want the raw value, so the file is read once more.
    LaunchableApp launchable_from(GDesktopAppInfo* desktop, GAppInfo* info, const AppEntry& entry) {
      LaunchableApp app;
      app.id = entry.id;
      app.name = entry.name;
      app.icon = entry.icon;
      const char* filename = g_desktop_app_info_get_filename(desktop);
      app.path = to_string(filename);
      const std::string generic = to_string(g_desktop_app_info_get_generic_name(desktop));
      app.description = !generic.empty() ? generic : to_string(g_app_info_get_description(info));
      app.terminal = g_desktop_app_info_get_boolean(desktop, "Terminal") != 0;
      app.dbus_activatable = g_desktop_app_info_get_boolean(desktop, "DBusActivatable") != 0;
      char* working = g_desktop_app_info_get_string(desktop, "Path");
      app.working_directory = to_string(working);
      g_free(working);

      launcher::Searchable& search = app.searchable;
      search.name = launcher::ascii_lower(app.name);
      search.generic_name = launcher::ascii_lower(generic);
      search.keywords = launcher::ascii_lower(join(g_desktop_app_info_get_keywords(desktop)));
      search.categories = launcher::ascii_lower(to_string(g_desktop_app_info_get_categories(desktop)));
      search.id = launcher::ascii_lower(app.id);

      GKeyFile* file = g_key_file_new();
      if (filename != nullptr && g_key_file_load_from_file(file, filename, G_KEY_FILE_NONE, nullptr) != 0) {
        char* exec = g_key_file_get_value(file, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_EXEC, nullptr);
        app.exec = to_string(exec);
        g_free(exec);
        // Names in other languages match too (docs/parity/launcher.md, "Other-language names").
        gchar** keys = g_key_file_get_keys(file, G_KEY_FILE_DESKTOP_GROUP, nullptr, nullptr);
        for (gchar** key = keys; key != nullptr && *key != nullptr; ++key) {
          if (std::strcmp(*key, "Name") != 0 && std::strncmp(*key, "Name[", 5) != 0) {
            continue;
          }
          char* value = g_key_file_get_value(file, G_KEY_FILE_DESKTOP_GROUP, *key, nullptr);
          const std::string alias = launcher::ascii_lower(to_string(value));
          g_free(value);
          if (!alias.empty()
              && alias != search.name
              && std::ranges::find(search.aliases, alias) == search.aliases.end()) {
            search.aliases.push_back(alias);
          }
        }
        g_strfreev(keys);
      } else {
        app.exec = entry.exec;
      }
      g_key_file_free(file);
      search.exec = launcher::ascii_lower(app.exec);
      return app;
    }

    // Runs on the worker thread.
    Scan scan() {
      Scan result;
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
        if (entry.id.empty()) {
          continue;
        }
        // LCH-03: NoDisplay, OnlyShowIn and NotShowIn (GIO never lists Hidden ones).
        if (g_app_info_should_show(info) != 0 && !entry.name.empty()) {
          result.launchable.push_back(launchable_from(desktop, info, entry));
        }
        entries.push_back(std::move(entry));
      }
      g_list_free_full(all, g_object_unref);

      // By name, as the reference orders them: where two entries claim the same loose
      // key, the first by name keeps it.
      std::ranges::stable_sort(entries, {}, &AppEntry::name);
      // The launcher's order: strcoll on the lower-cased name, so LC_COLLATE decides.
      std::ranges::stable_sort(result.launchable, [](const LaunchableApp& a, const LaunchableApp& b) {
        return std::strcoll(a.searchable.name.c_str(), b.searchable.name.c_str()) < 0;
      });
      result.entries = std::move(entries);
      return result;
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
      auto found = std::make_shared<Scan>(scan());
      post_to_main_context(context, [this, alive, found] {
        if (alive.expired() || (found->entries == entries_ && found->launchable == launchable_)) {
          return;
        }
        entries_ = std::move(found->entries);
        launchable_ = std::move(found->launchable);
        kLog.debug("{} desktop entries, {} for the launcher", entries_.size(), launchable_.size());
        signal_changed_.emit();
      });
    });
  }

} // namespace shelly::services
