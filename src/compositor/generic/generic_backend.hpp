#pragma once

#include "compositor/backend.hpp"

#include <cstdint>
#include <memory>
#include <vector>

struct wl_array;
struct wl_display;
struct wl_output;
struct wl_registry;
struct ext_workspace_manager_v1;
struct ext_workspace_group_handle_v1;
struct ext_workspace_handle_v1;
struct zwlr_foreign_toplevel_manager_v1;
struct zwlr_foreign_toplevel_handle_v1;

namespace shelly::compositor {

  // The backend for compositors Shelly has no dedicated integration for (ARCH-12).
  // It uses two generic Wayland protocols where the compositor offers them:
  //
  //   ext-workspace-v1                        workspaces, and switching between them
  //   wlr-foreign-toplevel-management-v1      the focused window, maximize, close
  //
  // Both are bound on GDK's own Wayland connection with a registry listener of our
  // own, so their events arrive on the main thread with GTK's (ARCH-21). A protocol
  // the compositor lacks simply leaves its capabilities off.
  class GenericBackend final : public Backend {
  public:
    // `display` is GDK's wl_display; null (not a Wayland session) gives a backend
    // without capabilities.
    explicit GenericBackend(wl_display* display);
    ~GenericBackend() override;

    [[nodiscard]] std::string_view name() const override { return "generic"; }
    [[nodiscard]] bool connected() const override { return display_ != nullptr; }
    [[nodiscard]] Capabilities capabilities() const override;
    [[nodiscard]] const std::vector<Workspace>& workspaces() const override { return workspaces_; }
    void switch_to(const Workspace& workspace) override;
    void switch_to_number(int number, const std::string& output) override;
    [[nodiscard]] const std::optional<Window>& active_window() const override { return active_window_; }
    [[nodiscard]] bool active_workspace_has_windows(const std::string& output) const override;
    void toggle_maximize() override;
    void close_active_window() override;

  private:
    struct Group;
    struct WorkspaceEntry;
    struct Toplevel;

    // Registry.
    static void
    on_global(void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry* registry, std::uint32_t name);

    // ext-workspace-v1.
    static void on_group(void* data, ext_workspace_manager_v1* manager, ext_workspace_group_handle_v1* handle);
    static void on_workspace(void* data, ext_workspace_manager_v1* manager, ext_workspace_handle_v1* handle);
    static void on_workspaces_done(void* data, ext_workspace_manager_v1* manager);
    static void on_workspaces_finished(void* data, ext_workspace_manager_v1* manager);
    static void on_group_capabilities(void* data, ext_workspace_group_handle_v1* handle, std::uint32_t capabilities);
    static void on_group_output_enter(void* data, ext_workspace_group_handle_v1* handle, wl_output* output);
    static void on_group_output_leave(void* data, ext_workspace_group_handle_v1* handle, wl_output* output);
    static void
    on_group_workspace_enter(void* data, ext_workspace_group_handle_v1* handle, ext_workspace_handle_v1* workspace);
    static void
    on_group_workspace_leave(void* data, ext_workspace_group_handle_v1* handle, ext_workspace_handle_v1* workspace);
    static void on_group_removed(void* data, ext_workspace_group_handle_v1* handle);
    static void on_workspace_id(void* data, ext_workspace_handle_v1* handle, const char* id);
    static void on_workspace_name(void* data, ext_workspace_handle_v1* handle, const char* name);
    static void on_workspace_coordinates(void* data, ext_workspace_handle_v1* handle, wl_array* coordinates);
    static void on_workspace_state(void* data, ext_workspace_handle_v1* handle, std::uint32_t state);
    static void on_workspace_capabilities(void* data, ext_workspace_handle_v1* handle, std::uint32_t capabilities);
    static void on_workspace_removed(void* data, ext_workspace_handle_v1* handle);

    // wlr-foreign-toplevel-management-v1.
    static void
    on_toplevel(void* data, zwlr_foreign_toplevel_manager_v1* manager, zwlr_foreign_toplevel_handle_v1* handle);
    static void on_toplevels_finished(void* data, zwlr_foreign_toplevel_manager_v1* manager);
    static void on_toplevel_title(void* data, zwlr_foreign_toplevel_handle_v1* handle, const char* title);
    static void on_toplevel_app_id(void* data, zwlr_foreign_toplevel_handle_v1* handle, const char* app_id);
    static void on_toplevel_output_enter(void* data, zwlr_foreign_toplevel_handle_v1* handle, wl_output* output);
    static void on_toplevel_output_leave(void* data, zwlr_foreign_toplevel_handle_v1* handle, wl_output* output);
    static void on_toplevel_state(void* data, zwlr_foreign_toplevel_handle_v1* handle, wl_array* state);
    static void on_toplevel_done(void* data, zwlr_foreign_toplevel_handle_v1* handle);
    static void on_toplevel_closed(void* data, zwlr_foreign_toplevel_handle_v1* handle);
    static void
    on_toplevel_parent(void* data, zwlr_foreign_toplevel_handle_v1* handle, zwlr_foreign_toplevel_handle_v1* parent);

    [[nodiscard]] Group* find_group(ext_workspace_group_handle_v1* handle);
    [[nodiscard]] WorkspaceEntry* find_workspace(ext_workspace_handle_v1* handle);
    [[nodiscard]] Group* group_of(const WorkspaceEntry& workspace);
    void clear_workspaces();
    void clear_toplevels();
    void rebuild_workspaces();
    void refresh_active_window();

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;

    ext_workspace_manager_v1* workspace_manager_ = nullptr;
    std::uint32_t workspace_manager_name_ = 0;
    std::vector<std::unique_ptr<Group>> groups_;
    std::vector<std::unique_ptr<WorkspaceEntry>> entries_;
    std::uint64_t next_workspace_serial_ = 1;

    zwlr_foreign_toplevel_manager_v1* toplevel_manager_ = nullptr;
    std::uint32_t toplevel_manager_name_ = 0;
    std::vector<std::unique_ptr<Toplevel>> toplevels_;
    Toplevel* active_toplevel_ = nullptr;

    std::vector<Workspace> workspaces_;
    std::optional<Window> active_window_;
  };

} // namespace shelly::compositor
