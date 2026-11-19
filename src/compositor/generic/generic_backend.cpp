#include "compositor/generic/generic_backend.hpp"

#include "core/log.hpp"
#include "ext-workspace-v1-client-protocol.h"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <gdk/wayland/gdkwayland.h>
#include <wayland-client.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"compositor"};

    // The newest protocol versions this code understands.
    constexpr std::uint32_t kWorkspaceVersion = 1;
    constexpr std::uint32_t kToplevelVersion = 3;

    // Connector name of an output ("DP-1"). The wl_output a protocol event hands us is
    // GDK's own proxy for that output, because both share one connection (ARCH-21), so
    // GDK's monitor list can name it.
    std::string output_name(wl_output* output) {
      if (output == nullptr) {
        return {};
      }
      GdkDisplay* display = gdk_display_get_default();
      if (display == nullptr || !GDK_IS_WAYLAND_DISPLAY(display)) {
        return {};
      }
      GListModel* monitors = gdk_display_get_monitors(display);
      const guint count = g_list_model_get_n_items(monitors);
      for (guint i = 0; i < count; ++i) {
        auto* monitor = static_cast<GdkMonitor*>(g_list_model_get_item(monitors, i));
        const bool match = GDK_IS_WAYLAND_MONITOR(monitor) && gdk_wayland_monitor_get_wl_output(monitor) == output;
        std::string name;
        if (match && gdk_monitor_get_connector(monitor) != nullptr) {
          name = gdk_monitor_get_connector(monitor);
        }
        g_object_unref(monitor);
        if (match) {
          return name;
        }
      }
      return {};
    }

    // "3" -> 3; anything that is not a plain positive number -> 0.
    int number_from_name(const std::string& name) {
      if (name.empty() || name.size() > 6) {
        return 0;
      }
      int value = 0;
      for (const char c : name) {
        if (c < '0' || c > '9') {
          return 0;
        }
        value = value * 10 + (c - '0');
      }
      return value;
    }

    template <typename T> void erase_value(std::vector<T>& values, const T& value) {
      values.erase(std::remove(values.begin(), values.end(), value), values.end());
    }

  } // namespace

  // ---- State kept per protocol object ------------------------------------------------------------

  struct GenericBackend::Group {
    GenericBackend* backend = nullptr;
    ext_workspace_group_handle_v1* handle = nullptr;
    std::vector<wl_output*> outputs;
    std::vector<ext_workspace_handle_v1*> workspaces;
    std::uint32_t capabilities = 0;
  };

  struct GenericBackend::WorkspaceEntry {
    GenericBackend* backend = nullptr;
    ext_workspace_handle_v1* handle = nullptr;
    std::uint64_t serial = 0; // Arrival order, and the fallback identity.
    std::string id;
    std::string name;
    std::vector<std::uint32_t> coordinates;
    std::uint32_t state = 0;
    std::uint32_t capabilities = 0;
  };

  struct GenericBackend::Toplevel {
    GenericBackend* backend = nullptr;
    zwlr_foreign_toplevel_handle_v1* handle = nullptr;
    std::string title;
    std::string app_id;
    std::vector<wl_output*> outputs;
    bool activated = false;
    bool maximized = false;
    bool fullscreen = false;
    bool minimized = false; // BAR-15: a minimised window does not count as on the workspace.
  };

  namespace {

    // Listener tables. The functions are private statics of GenericBackend, so the
    // tables are filled in by a friend-free trick: GenericBackend passes them in.
    struct Listeners {
      wl_registry_listener registry;
      ext_workspace_manager_v1_listener workspace_manager;
      ext_workspace_group_handle_v1_listener group;
      ext_workspace_handle_v1_listener workspace;
      zwlr_foreign_toplevel_manager_v1_listener toplevel_manager;
      zwlr_foreign_toplevel_handle_v1_listener toplevel;
    };

    Listeners& listeners() {
      static Listeners instance{};
      return instance;
    }

  } // namespace

  // ---- Set-up and tear-down ------------------------------------------------------------------------

  GenericBackend::GenericBackend(wl_display* display) : display_(display) {
    Listeners& table = listeners();
    table.registry = {.global = &GenericBackend::on_global, .global_remove = &GenericBackend::on_global_remove};
    table.workspace_manager = {
        .workspace_group = &GenericBackend::on_group,
        .workspace = &GenericBackend::on_workspace,
        .done = &GenericBackend::on_workspaces_done,
        .finished = &GenericBackend::on_workspaces_finished,
    };
    table.group = {
        .capabilities = &GenericBackend::on_group_capabilities,
        .output_enter = &GenericBackend::on_group_output_enter,
        .output_leave = &GenericBackend::on_group_output_leave,
        .workspace_enter = &GenericBackend::on_group_workspace_enter,
        .workspace_leave = &GenericBackend::on_group_workspace_leave,
        .removed = &GenericBackend::on_group_removed,
    };
    table.workspace = {
        .id = &GenericBackend::on_workspace_id,
        .name = &GenericBackend::on_workspace_name,
        .coordinates = &GenericBackend::on_workspace_coordinates,
        .state = &GenericBackend::on_workspace_state,
        .capabilities = &GenericBackend::on_workspace_capabilities,
        .removed = &GenericBackend::on_workspace_removed,
    };
    table.toplevel_manager = {
        .toplevel = &GenericBackend::on_toplevel,
        .finished = &GenericBackend::on_toplevels_finished,
    };
    table.toplevel = {
        .title = &GenericBackend::on_toplevel_title,
        .app_id = &GenericBackend::on_toplevel_app_id,
        .output_enter = &GenericBackend::on_toplevel_output_enter,
        .output_leave = &GenericBackend::on_toplevel_output_leave,
        .state = &GenericBackend::on_toplevel_state,
        .done = &GenericBackend::on_toplevel_done,
        .closed = &GenericBackend::on_toplevel_closed,
        .parent = &GenericBackend::on_toplevel_parent,
    };

    if (display_ == nullptr) {
      kLog.warning("not a Wayland session: no workspace or window information");
      return;
    }
    // Our own registry on GDK's connection. Its events are dispatched with GTK's on the
    // main thread; no second connection is opened (ARCH-21).
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &table.registry, this);
  }

  GenericBackend::~GenericBackend() {
    clear_toplevels();
    clear_workspaces();
    if (toplevel_manager_ != nullptr) {
      zwlr_foreign_toplevel_manager_v1_destroy(toplevel_manager_);
    }
    if (workspace_manager_ != nullptr) {
      ext_workspace_manager_v1_destroy(workspace_manager_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
  }

  void GenericBackend::clear_workspaces() {
    for (const std::unique_ptr<WorkspaceEntry>& entry : entries_) {
      ext_workspace_handle_v1_destroy(entry->handle);
    }
    entries_.clear();
    for (const std::unique_ptr<Group>& group : groups_) {
      ext_workspace_group_handle_v1_destroy(group->handle);
    }
    groups_.clear();
  }

  void GenericBackend::clear_toplevels() {
    active_toplevel_ = nullptr;
    for (const std::unique_ptr<Toplevel>& toplevel : toplevels_) {
      zwlr_foreign_toplevel_handle_v1_destroy(toplevel->handle);
    }
    toplevels_.clear();
  }

  Capabilities GenericBackend::capabilities() const {
    Capabilities capabilities;
    capabilities.workspaces = workspace_manager_ != nullptr;
    // ext-workspace-v1 does not say which workspaces have windows.
    capabilities.workspace_occupancy = false;
    capabilities.workspace_by_number = std::ranges::any_of(groups_, [](const std::unique_ptr<Group>& group) {
      return (group->capabilities & EXT_WORKSPACE_GROUP_HANDLE_V1_GROUP_CAPABILITIES_CREATE_WORKSPACE) != 0;
    });
    capabilities.active_window = toplevel_manager_ != nullptr;
    capabilities.maximize = toplevel_manager_ != nullptr;
    capabilities.close = toplevel_manager_ != nullptr;
    return capabilities;
  }

  // ---- Registry --------------------------------------------------------------------------------------

  void GenericBackend::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version
  ) {
    auto* self = static_cast<GenericBackend*>(data);

    if (std::strcmp(interface, ext_workspace_manager_v1_interface.name) == 0 && self->workspace_manager_ == nullptr) {
      self->workspace_manager_ = static_cast<ext_workspace_manager_v1*>(
          wl_registry_bind(registry, name, &ext_workspace_manager_v1_interface, std::min(version, kWorkspaceVersion))
      );
      self->workspace_manager_name_ = name;
      ext_workspace_manager_v1_add_listener(self->workspace_manager_, &listeners().workspace_manager, self);
      kLog.debug("bound ext-workspace-v1");
      self->signal_availability_changed_.emit();
      return;
    }

    if (std::strcmp(interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0
        && self->toplevel_manager_ == nullptr) {
      self->toplevel_manager_ = static_cast<zwlr_foreign_toplevel_manager_v1*>(wl_registry_bind(
          registry, name, &zwlr_foreign_toplevel_manager_v1_interface, std::min(version, kToplevelVersion)
      ));
      self->toplevel_manager_name_ = name;
      zwlr_foreign_toplevel_manager_v1_add_listener(self->toplevel_manager_, &listeners().toplevel_manager, self);
      kLog.debug("bound wlr-foreign-toplevel-management-v1");
      self->signal_availability_changed_.emit();
    }
  }

  void GenericBackend::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<GenericBackend*>(data);

    if (self->workspace_manager_ != nullptr && name == self->workspace_manager_name_) {
      self->clear_workspaces();
      ext_workspace_manager_v1_destroy(self->workspace_manager_);
      self->workspace_manager_ = nullptr;
      self->rebuild_workspaces();
      self->signal_availability_changed_.emit();
    } else if (self->toplevel_manager_ != nullptr && name == self->toplevel_manager_name_) {
      self->clear_toplevels();
      zwlr_foreign_toplevel_manager_v1_destroy(self->toplevel_manager_);
      self->toplevel_manager_ = nullptr;
      self->refresh_active_window();
      self->signal_availability_changed_.emit();
    }
  }

  // ---- ext-workspace-v1 ----------------------------------------------------------------------------
  //
  // The compositor sends any number of changes and then `done`. Nothing is published
  // before `done`, so the workspace list is never seen half-updated.

  GenericBackend::Group* GenericBackend::find_group(ext_workspace_group_handle_v1* handle) {
    for (const std::unique_ptr<Group>& group : groups_) {
      if (group->handle == handle) {
        return group.get();
      }
    }
    return nullptr;
  }

  GenericBackend::WorkspaceEntry* GenericBackend::find_workspace(ext_workspace_handle_v1* handle) {
    for (const std::unique_ptr<WorkspaceEntry>& entry : entries_) {
      if (entry->handle == handle) {
        return entry.get();
      }
    }
    return nullptr;
  }

  GenericBackend::Group* GenericBackend::group_of(const WorkspaceEntry& workspace) {
    for (const std::unique_ptr<Group>& group : groups_) {
      if (std::ranges::find(group->workspaces, workspace.handle) != group->workspaces.end()) {
        return group.get();
      }
    }
    return nullptr;
  }

  void GenericBackend::on_group(void* data, ext_workspace_manager_v1*, ext_workspace_group_handle_v1* handle) {
    auto* self = static_cast<GenericBackend*>(data);
    auto group = std::make_unique<Group>();
    group->backend = self;
    group->handle = handle;
    ext_workspace_group_handle_v1_add_listener(handle, &listeners().group, group.get());
    self->groups_.push_back(std::move(group));
  }

  void GenericBackend::on_workspace(void* data, ext_workspace_manager_v1*, ext_workspace_handle_v1* handle) {
    auto* self = static_cast<GenericBackend*>(data);
    auto entry = std::make_unique<WorkspaceEntry>();
    entry->backend = self;
    entry->handle = handle;
    entry->serial = self->next_workspace_serial_++;
    ext_workspace_handle_v1_add_listener(handle, &listeners().workspace, entry.get());
    self->entries_.push_back(std::move(entry));
  }

  void GenericBackend::on_workspaces_done(void* data, ext_workspace_manager_v1*) {
    static_cast<GenericBackend*>(data)->rebuild_workspaces();
  }

  void GenericBackend::on_workspaces_finished(void* data, ext_workspace_manager_v1*) {
    auto* self = static_cast<GenericBackend*>(data);
    self->clear_workspaces();
    if (self->workspace_manager_ != nullptr) {
      ext_workspace_manager_v1_destroy(self->workspace_manager_);
      self->workspace_manager_ = nullptr;
    }
    self->rebuild_workspaces();
    self->signal_availability_changed_.emit();
  }

  void GenericBackend::on_group_capabilities(void* data, ext_workspace_group_handle_v1*, std::uint32_t capabilities) {
    auto* group = static_cast<Group*>(data);
    const bool changed = group->capabilities != capabilities;
    group->capabilities = capabilities;
    if (changed) {
      group->backend->signal_availability_changed_.emit();
    }
  }

  void GenericBackend::on_group_output_enter(void* data, ext_workspace_group_handle_v1*, wl_output* output) {
    static_cast<Group*>(data)->outputs.push_back(output);
  }

  void GenericBackend::on_group_output_leave(void* data, ext_workspace_group_handle_v1*, wl_output* output) {
    erase_value(static_cast<Group*>(data)->outputs, output);
  }

  void GenericBackend::on_group_workspace_enter(
      void* data, ext_workspace_group_handle_v1*, ext_workspace_handle_v1* workspace
  ) {
    static_cast<Group*>(data)->workspaces.push_back(workspace);
  }

  void GenericBackend::on_group_workspace_leave(
      void* data, ext_workspace_group_handle_v1*, ext_workspace_handle_v1* workspace
  ) {
    erase_value(static_cast<Group*>(data)->workspaces, workspace);
  }

  void GenericBackend::on_group_removed(void* data, ext_workspace_group_handle_v1* handle) {
    auto* group = static_cast<Group*>(data);
    GenericBackend* self = group->backend;
    ext_workspace_group_handle_v1_destroy(handle);
    std::erase_if(self->groups_, [group](const std::unique_ptr<Group>& candidate) { return candidate.get() == group; });
  }

  void GenericBackend::on_workspace_id(void* data, ext_workspace_handle_v1*, const char* id) {
    static_cast<WorkspaceEntry*>(data)->id = id != nullptr ? id : "";
  }

  void GenericBackend::on_workspace_name(void* data, ext_workspace_handle_v1*, const char* name) {
    static_cast<WorkspaceEntry*>(data)->name = name != nullptr ? name : "";
  }

  void GenericBackend::on_workspace_coordinates(void* data, ext_workspace_handle_v1*, wl_array* coordinates) {
    auto* entry = static_cast<WorkspaceEntry*>(data);
    const auto* values = static_cast<const std::uint32_t*>(coordinates->data);
    entry->coordinates.assign(values, values + coordinates->size / sizeof(std::uint32_t));
  }

  void GenericBackend::on_workspace_state(void* data, ext_workspace_handle_v1*, std::uint32_t state) {
    static_cast<WorkspaceEntry*>(data)->state = state;
  }

  void GenericBackend::on_workspace_capabilities(void* data, ext_workspace_handle_v1*, std::uint32_t capabilities) {
    static_cast<WorkspaceEntry*>(data)->capabilities = capabilities;
  }

  void GenericBackend::on_workspace_removed(void* data, ext_workspace_handle_v1* handle) {
    auto* entry = static_cast<WorkspaceEntry*>(data);
    GenericBackend* self = entry->backend;
    for (const std::unique_ptr<Group>& group : self->groups_) {
      erase_value(group->workspaces, handle);
    }
    ext_workspace_handle_v1_destroy(handle);
    std::erase_if(self->entries_, [entry](const std::unique_ptr<WorkspaceEntry>& candidate) {
      return candidate.get() == entry;
    });
  }

  void GenericBackend::rebuild_workspaces() {
    // The output that has focus is not part of the protocol. The focused window's
    // output stands in for it; with a single output there is nothing to decide.
    std::string focused_output;
    if (active_toplevel_ != nullptr && !active_toplevel_->outputs.empty()) {
      focused_output = output_name(active_toplevel_->outputs.front());
    }
    std::size_t output_count = 0;
    for (const std::unique_ptr<Group>& group : groups_) {
      output_count += group->outputs.size();
    }

    struct Sortable {
      Workspace workspace;
      std::size_t group_index = 0;
      std::vector<std::uint32_t> coordinates;
      std::uint64_t serial = 0;
    };
    std::vector<Sortable> sortable;

    for (const std::unique_ptr<WorkspaceEntry>& entry : entries_) {
      // "Hidden" workspaces are ones the compositor asks switchers not to show.
      if ((entry->state & EXT_WORKSPACE_HANDLE_V1_STATE_HIDDEN) != 0) {
        continue;
      }
      Sortable item;
      item.serial = entry->serial;
      item.coordinates = entry->coordinates;
      item.group_index = groups_.size();

      Workspace& workspace = item.workspace;
      // The protocol's own id is optional; the arrival number is unique for as long as
      // the workspace exists.
      workspace.id = entry->id.empty() ? std::format("ws-{}", entry->serial) : entry->id;
      workspace.name = entry->name;
      workspace.number = number_from_name(entry->name);
      workspace.active = (entry->state & EXT_WORKSPACE_HANDLE_V1_STATE_ACTIVE) != 0;
      workspace.urgent = (entry->state & EXT_WORKSPACE_HANDLE_V1_STATE_URGENT) != 0;
      // Not reported by the protocol (capabilities().workspace_occupancy is false). A
      // workspace that exists is treated as occupied, which is right for compositors
      // that create workspaces on demand.
      workspace.occupied = true;

      for (std::size_t i = 0; i < groups_.size(); ++i) {
        const Group& group = *groups_[i];
        if (std::ranges::find(group.workspaces, entry->handle) == group.workspaces.end()) {
          continue;
        }
        item.group_index = i;
        if (!group.outputs.empty()) {
          workspace.output = output_name(group.outputs.front());
        }
        break;
      }
      workspace.focused =
          workspace.active && (output_count <= 1 || (!focused_output.empty() && workspace.output == focused_output));
      sortable.push_back(std::move(item));
    }

    // Order: by output group, then by number where there is one, then by the
    // compositor's coordinates, then by arrival.
    std::ranges::stable_sort(sortable, [](const Sortable& a, const Sortable& b) {
      if (a.group_index != b.group_index) {
        return a.group_index < b.group_index;
      }
      const bool a_numbered = a.workspace.number > 0;
      const bool b_numbered = b.workspace.number > 0;
      if (a_numbered != b_numbered) {
        return a_numbered;
      }
      if (a_numbered && a.workspace.number != b.workspace.number) {
        return a.workspace.number < b.workspace.number;
      }
      if (a.coordinates != b.coordinates) {
        return a.coordinates < b.coordinates;
      }
      return a.serial < b.serial;
    });

    std::vector<Workspace> next;
    next.reserve(sortable.size());
    for (Sortable& item : sortable) {
      next.push_back(std::move(item.workspace));
    }
    if (next != workspaces_) {
      workspaces_ = std::move(next);
      signal_workspaces_changed_.emit();
    }
  }

  void GenericBackend::switch_to(const Workspace& workspace) {
    if (workspace_manager_ == nullptr) {
      return;
    }
    for (const std::unique_ptr<WorkspaceEntry>& entry : entries_) {
      const std::string id = entry->id.empty() ? std::format("ws-{}", entry->serial) : entry->id;
      if (id != workspace.id) {
        continue;
      }
      ext_workspace_handle_v1_activate(entry->handle);
      ext_workspace_manager_v1_commit(workspace_manager_);
      wl_display_flush(display_);
      return;
    }
  }

  void GenericBackend::switch_to_number(int number, const std::string& output) {
    if (workspace_manager_ == nullptr || number <= 0) {
      return;
    }
    // An existing workspace with that number on that output, if there is one.
    for (const Workspace& workspace : workspaces_) {
      if (workspace.number == number && (output.empty() || workspace.output.empty() || workspace.output == output)) {
        switch_to(workspace);
        return;
      }
    }
    // Otherwise ask the compositor to create it, where it lets clients do that.
    for (const std::unique_ptr<Group>& group : groups_) {
      const bool can_create =
          (group->capabilities & EXT_WORKSPACE_GROUP_HANDLE_V1_GROUP_CAPABILITIES_CREATE_WORKSPACE) != 0;
      const bool on_output = output.empty()
          || group->outputs.empty()
          || std::ranges::any_of(group->outputs,
                                 [&output](wl_output* candidate) { return output_name(candidate) == output; });
      if (can_create && on_output) {
        ext_workspace_group_handle_v1_create_workspace(group->handle, std::format("{}", number).c_str());
        ext_workspace_manager_v1_commit(workspace_manager_);
        wl_display_flush(display_);
        return;
      }
    }
    kLog.debug("workspace {} does not exist and this compositor cannot create it on request", number);
  }

  // ---- wlr-foreign-toplevel-management-v1 --------------------------------------------------------
  //
  // Each toplevel sends its changes and then `done`; the focused window is re-read then.

  void
  GenericBackend::on_toplevel(void* data, zwlr_foreign_toplevel_manager_v1*, zwlr_foreign_toplevel_handle_v1* handle) {
    auto* self = static_cast<GenericBackend*>(data);
    auto toplevel = std::make_unique<Toplevel>();
    toplevel->backend = self;
    toplevel->handle = handle;
    zwlr_foreign_toplevel_handle_v1_add_listener(handle, &listeners().toplevel, toplevel.get());
    self->toplevels_.push_back(std::move(toplevel));
  }

  void GenericBackend::on_toplevels_finished(void* data, zwlr_foreign_toplevel_manager_v1*) {
    auto* self = static_cast<GenericBackend*>(data);
    self->clear_toplevels();
    if (self->toplevel_manager_ != nullptr) {
      zwlr_foreign_toplevel_manager_v1_destroy(self->toplevel_manager_);
      self->toplevel_manager_ = nullptr;
    }
    self->refresh_active_window();
    self->signal_availability_changed_.emit();
  }

  void GenericBackend::on_toplevel_title(void* data, zwlr_foreign_toplevel_handle_v1*, const char* title) {
    static_cast<Toplevel*>(data)->title = title != nullptr ? title : "";
  }

  void GenericBackend::on_toplevel_app_id(void* data, zwlr_foreign_toplevel_handle_v1*, const char* app_id) {
    static_cast<Toplevel*>(data)->app_id = app_id != nullptr ? app_id : "";
  }

  void GenericBackend::on_toplevel_output_enter(void* data, zwlr_foreign_toplevel_handle_v1*, wl_output* output) {
    static_cast<Toplevel*>(data)->outputs.push_back(output);
  }

  void GenericBackend::on_toplevel_output_leave(void* data, zwlr_foreign_toplevel_handle_v1*, wl_output* output) {
    erase_value(static_cast<Toplevel*>(data)->outputs, output);
  }

  void GenericBackend::on_toplevel_state(void* data, zwlr_foreign_toplevel_handle_v1*, wl_array* state) {
    auto* toplevel = static_cast<Toplevel*>(data);
    toplevel->activated = false;
    toplevel->maximized = false;
    toplevel->fullscreen = false;
    toplevel->minimized = false;
    const auto* values = static_cast<const std::uint32_t*>(state->data);
    const std::size_t count = state->size / sizeof(std::uint32_t);
    for (std::size_t i = 0; i < count; ++i) {
      switch (values[i]) {
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED:
        toplevel->activated = true;
        break;
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MAXIMIZED:
        toplevel->maximized = true;
        break;
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN:
        toplevel->fullscreen = true;
        break;
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED:
        toplevel->minimized = true;
        break;
      default:
        break;
      }
    }
  }

  void GenericBackend::on_toplevel_done(void* data, zwlr_foreign_toplevel_handle_v1*) {
    auto* toplevel = static_cast<Toplevel*>(data);
    GenericBackend* self = toplevel->backend;
    if (toplevel->activated) {
      // The one that became active most recently wins.
      self->active_toplevel_ = toplevel;
    } else if (self->active_toplevel_ == toplevel) {
      self->active_toplevel_ = nullptr;
    }
    self->refresh_active_window();
    self->signal_windows_changed_.emit(); // Opened, moved or minimised (BAR-15).
  }

  void GenericBackend::on_toplevel_closed(void* data, zwlr_foreign_toplevel_handle_v1* handle) {
    auto* toplevel = static_cast<Toplevel*>(data);
    GenericBackend* self = toplevel->backend;
    if (self->active_toplevel_ == toplevel) {
      self->active_toplevel_ = nullptr;
    }
    zwlr_foreign_toplevel_handle_v1_destroy(handle);
    std::erase_if(self->toplevels_, [toplevel](const std::unique_ptr<Toplevel>& candidate) {
      return candidate.get() == toplevel;
    });
    self->refresh_active_window();
    self->signal_windows_changed_.emit();
  }

  // The reference's activeWorkspaceHasWindows without a window list per workspace:
  // ext-workspace-v1 does not say which workspace a window is on, so a window on the
  // output that is not minimised stands for it. No active workspace on the output (or no
  // ext-workspace-v1 at all) means no windows, as in the reference.
  bool GenericBackend::active_workspace_has_windows(const std::string& output) const {
    if (!Backend::active_workspace_has_windows(output)) {
      return false;
    }
    return std::ranges::any_of(toplevels_, [&output](const std::unique_ptr<Toplevel>& toplevel) {
      return !toplevel->minimized && std::ranges::any_of(toplevel->outputs, [&output](wl_output* candidate) {
        return output_name(candidate) == output;
      });
    });
  }

  void GenericBackend::on_toplevel_parent(void*, zwlr_foreign_toplevel_handle_v1*, zwlr_foreign_toplevel_handle_v1*) {}

  void GenericBackend::refresh_active_window() {
    if (active_toplevel_ == nullptr) {
      // Focus may have moved to a toplevel that was already marked active.
      for (const std::unique_ptr<Toplevel>& toplevel : toplevels_) {
        if (toplevel->activated) {
          active_toplevel_ = toplevel.get();
          break;
        }
      }
    }

    std::optional<Window> next;
    if (active_toplevel_ != nullptr) {
      Window window;
      window.app_id = active_toplevel_->app_id;
      window.title = active_toplevel_->title;
      if (!active_toplevel_->outputs.empty()) {
        window.output = output_name(active_toplevel_->outputs.front());
      }
      next = std::move(window);
    }
    if (next != active_window_) {
      active_window_ = std::move(next);
      signal_active_window_changed_.emit();
      // Which workspace counts as focused depends on the focused window's output.
      rebuild_workspaces();
    }
  }

  void GenericBackend::toggle_maximize() {
    if (active_toplevel_ == nullptr) {
      return;
    }
    if (active_toplevel_->maximized) {
      zwlr_foreign_toplevel_handle_v1_unset_maximized(active_toplevel_->handle);
    } else {
      zwlr_foreign_toplevel_handle_v1_set_maximized(active_toplevel_->handle);
    }
    wl_display_flush(display_);
  }

  void GenericBackend::close_active_window() {
    if (active_toplevel_ == nullptr) {
      return;
    }
    zwlr_foreign_toplevel_handle_v1_close(active_toplevel_->handle);
    wl_display_flush(display_);
  }

} // namespace shelly::compositor
