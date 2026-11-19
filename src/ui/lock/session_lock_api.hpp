#pragma once

// gtk4-layer-shell's session-lock API (LOCK-20; docs/parity/lockscreen.md, point 1).
//
// gtk4-layer-shell 1.1 and later carry it in the same library as the layer-shell API.
// Some distributions ship the library without its header (Ubuntu's libgtk4-layer-shell-dev
// 1.3.0 installs gtk4-layer-shell.h alone); then the declarations below, those of
// upstream's gtk4-session-lock.h, stand in. They are checked against the library's
// exported symbols and its GObject introspection data.

#if __has_include(<gtk4-session-lock.h>)
#include <gtk4-session-lock.h>
#elif __has_include(<gtk4-layer-shell/gtk4-session-lock.h>)
#include <gtk4-layer-shell/gtk4-session-lock.h>
#else
#include <gtk/gtk.h>

G_BEGIN_DECLS

typedef struct _GtkSessionLockInstance GtkSessionLockInstance;

GType gtk_session_lock_instance_get_type(void);

// Whether the platform is Wayland and the compositor offers ext-session-lock-v1. May block
// for one roundtrip the first time it is called.
gboolean gtk_session_lock_is_supported(void);

GtkSessionLockInstance* gtk_session_lock_instance_new(void);

// Starts locking. Emits ::failed (possibly before it returns) or, later, ::locked. Emits
// ::monitor for every monitor before it returns, and for every monitor added while locked.
gboolean gtk_session_lock_instance_lock(GtkSessionLockInstance* self);

// Unlocks if this instance holds the lock, emitting ::unlocked.
void gtk_session_lock_instance_unlock(GtkSessionLockInstance* self);

gboolean gtk_session_lock_instance_is_locked(GtkSessionLockInstance* self);

// Makes an unrealized window the lock surface of `monitor`. The library unmaps it and calls
// gtk_window_destroy() on it when the lock ends or the monitor goes away.
void gtk_session_lock_instance_assign_window_to_monitor(
    GtkSessionLockInstance* self, GtkWindow* window, GdkMonitor* monitor
);

G_END_DECLS
#endif
