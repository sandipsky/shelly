#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

using GMainContext = struct _GMainContext;

class Calculator; // libqalculate

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // One evaluated expression (LCH-05).
  struct Calculation {
    std::string value;      // "42", "3.937 in": what Enter copies.
    std::string expression; // What was typed.

    bool operator==(const Calculation&) const = default;
  };

  // libqalculate, set up and called as the reference's calculator provider does
  // (src/launcher/math_provider.cpp), so units and functions behave the same (LCH-05):
  //
  //   - only text with a digit in it is evaluated;
  //   - the global and the user's own definitions are loaded, and exchange rates only
  //     from what is already on disk: nothing is ever downloaded (LCH-05, NFR-05);
  //   - functions that run programs or touch files (command, plot, load, export) are
  //     switched off, so a pasted expression cannot run anything;
  //   - an evaluation is cut off after 200 ms; an error, an empty answer or an answer
  //     that only repeats the input is no calculation.
  //
  // Not thread-safe: libqalculate keeps one global calculator, so an engine is made,
  // used and destroyed on a single thread.
  class CalculatorEngine {
  public:
    CalculatorEngine();
    ~CalculatorEngine();
    CalculatorEngine(const CalculatorEngine&) = delete;
    CalculatorEngine& operator=(const CalculatorEngine&) = delete;

    // Nothing when `text` is not a calculation.
    [[nodiscard]] std::optional<Calculation> evaluate(std::string_view text);

    // The reference's cheap filter: text without a digit is never evaluated.
    [[nodiscard]] static bool looks_like_math(std::string_view text);

  private:
    std::unique_ptr<::Calculator> calculator_;
  };

  // The launcher's calculator: a CalculatorEngine on a worker thread, because loading
  // the definitions takes a while and an evaluation may take up to 200 ms (NFR-01).
  class CalculatorService {
  public:
    CalculatorService();
    ~CalculatorService();
    CalculatorService(const CalculatorService&) = delete;
    CalculatorService& operator=(const CalculatorService&) = delete;

    // Loads libqalculate's definitions ahead of the first query. Cheap after the first call.
    void prepare();

    // Evaluates `text` off the main loop and hands the outcome to `done` on the main loop.
    // Only the newest query is answered: a query asked while an older one is on its way
    // supersedes it, and the older one's `done` never runs.
    void evaluate(std::string text, std::function<void(std::optional<Calculation>)> done);

  private:
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    // Counts queries; a job whose number is no longer the newest is dropped.
    std::shared_ptr<std::atomic<std::uint64_t>> generation_;
    // Lives on the worker thread; created there by the first job.
    std::shared_ptr<std::unique_ptr<CalculatorEngine>> engine_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
