#pragma once

#include <functional>

using GMainContext = struct _GMainContext;

namespace shelly {

  // Runs `function` on the thread that iterates `context`: how a worker thread hands a
  // result back to the main loop (NFR-01). Safe to call from any thread.
  //
  // Deliberately not g_main_context_invoke(): called from a worker thread while nobody
  // happens to be iterating the default context, that would run the function on the
  // worker.
  void post_to_main_context(GMainContext* context, std::function<void()> function);

} // namespace shelly
