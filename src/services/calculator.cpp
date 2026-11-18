// The calculator follows Noctalia v5.5.0's src/launcher/math_provider.cpp.
// Copyright (c) 2026 noctalia-dev. MIT License; see THIRD_PARTY_NOTICES.md.

#include "services/calculator.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <cctype>
#include <glib.h>
#include <libqalculate/BuiltinFunctions.h>
#include <libqalculate/Calculator.h>
#include <libqalculate/Function.h>
#include <libqalculate/util.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"calculator"};

    // The reference gives an evaluation this long before it is cut off.
    constexpr int kEvaluationMs = 200;

    std::string trimmed(std::string_view text) {
      std::size_t begin = 0;
      std::size_t end = text.size();
      while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
      }
      while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
      }
      return std::string(text.substr(begin, end - begin));
    }

  } // namespace

  // ---- CalculatorEngine ---------------------------------------------------------------------

  CalculatorEngine::CalculatorEngine() : calculator_(std::make_unique<::Calculator>()) {
    // Rates already on disk first, so currency units pick them up. Nothing is fetched:
    // the reference downloads rates only when asked to, and Shelly never asks (LCH-05).
    calculator_->loadExchangeRates();
    calculator_->loadGlobalDefinitions();
    calculator_->loadLocalDefinitions();
    // These run programs or touch files, so a pasted expression could run code while it
    // is typed. After loadLocalDefinitions(), which re-activates functions.
    for (const int id : {FUNCTION_ID_COMMAND, FUNCTION_ID_PLOT, FUNCTION_ID_LOAD, FUNCTION_ID_EXPORT}) {
      if (MathFunction* function = calculator_->getFunctionById(id); function != nullptr) {
        function->setActive(false);
      }
    }
    kLog.debug("libqalculate ready");
  }

  CalculatorEngine::~CalculatorEngine() = default;

  bool CalculatorEngine::looks_like_math(std::string_view text) {
    // The launcher asks the calculator only from two characters on (the reference's
    // global-provider minimum). Letters and spaces are kept, so conversions like
    // "10 cm to in" still reach it.
    return trimmed(text).size() >= 2 && std::ranges::any_of(text, [](char c) { return c >= '0' && c <= '9'; });
  }

  std::optional<Calculation> CalculatorEngine::evaluate(std::string_view text) {
    if (!looks_like_math(text)) {
      return std::nullopt;
    }
    const std::string localized = trimmed(text);
    if (localized.empty()) {
      return std::nullopt;
    }

    // Drop messages left over from the last evaluation.
    calculator_->clearMessages();

    EvaluationOptions evaluation = default_user_evaluation_options;
    evaluation.parse_options.dot_as_separator = calculator_->default_dot_as_separator;
    PrintOptions print = default_print_options;
    print.use_unicode_signs = false;
    // One rounded value rather than "interval(a, b)".
    print.interval_display = INTERVAL_DISPLAY_SIGNIFICANT_DIGITS;

    // libqalculate wants '.' decimals inside; the locale's signs are converted first.
    const std::string input = calculator_->unlocalizeExpression(localized, evaluation.parse_options);
    if (input.empty()) {
      return std::nullopt;
    }
    std::string output = calculator_->calculateAndPrint(input, kEvaluationMs, evaluation, print);

    bool error = false;
    for (CalculatorMessage* message = calculator_->message(); message != nullptr;
         message = calculator_->nextMessage()) {
      error = error || message->type() == MESSAGE_ERROR;
    }
    // Errors and no-ops, such as a bare number, are not calculations.
    if (error || output.empty() || output == input || output == localized) {
      return std::nullopt;
    }
    return Calculation{std::move(output), std::string(text)};
  }

  // ---- CalculatorService ----------------------------------------------------------------------

  CalculatorService::CalculatorService()
      : context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        generation_(std::make_shared<std::atomic<std::uint64_t>>(0)),
        engine_(std::make_shared<std::unique_ptr<CalculatorEngine>>()), worker_(std::make_unique<SerialWorker>()) {}

  CalculatorService::~CalculatorService() {
    // Pending queries are pointless now; the engine goes on the thread that made it.
    generation_->fetch_add(1);
    worker_->post([engine = engine_] { engine->reset(); });
    worker_.reset();
    alive_.reset();
    g_main_context_unref(context_);
  }

  void CalculatorService::prepare() {
    worker_->post([engine = engine_] {
      if (!*engine) {
        *engine = std::make_unique<CalculatorEngine>();
      }
    });
  }

  void CalculatorService::evaluate(std::string text, std::function<void(std::optional<Calculation>)> done) {
    const std::uint64_t generation = generation_->fetch_add(1) + 1;
    // Most of what is typed in a launcher is not a calculation: answer at once.
    if (!CalculatorEngine::looks_like_math(text)) {
      done(std::nullopt);
      return;
    }
    worker_->post([engine = engine_, counter = generation_, generation, text = std::move(text), done = std::move(done),
                   context = context_, alive = std::weak_ptr<bool>{alive_}]() mutable {
      if (counter->load() != generation) {
        return; // Superseded before it started.
      }
      if (!*engine) {
        *engine = std::make_unique<CalculatorEngine>();
      }
      std::optional<Calculation> result = (*engine)->evaluate(text);
      post_to_main_context(context, [alive, counter, generation, result = std::move(result), done = std::move(done)] {
        if (alive.expired() || counter->load() != generation) {
          return;
        }
        done(result);
      });
    });
  }

} // namespace shelly::services
