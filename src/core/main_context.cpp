#include "core/main_context.hpp"

#include <glib.h>
#include <utility>

namespace shelly {

  void post_to_main_context(GMainContext* context, std::function<void()> function) {
    auto* boxed = new std::function<void()>(std::move(function));
    GSource* source = g_idle_source_new();
    g_source_set_priority(source, G_PRIORITY_DEFAULT);
    g_source_set_callback(
        source,
        [](gpointer data) -> gboolean {
          (*static_cast<std::function<void()>*>(data))();
          return G_SOURCE_REMOVE;
        },
        boxed, [](gpointer data) { delete static_cast<std::function<void()>*>(data); }
    );
    g_source_attach(source, context);
    g_source_unref(source);
  }

} // namespace shelly
