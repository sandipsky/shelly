#include "services/nvml.hpp"

#include <dlfcn.h>
#include <type_traits>

namespace shelly::services {

  namespace {

    // The part of NVML's C interface used here (nvml.h; stable since NVML 4).
    constexpr int kSuccess = 0;        // NVML_SUCCESS
    constexpr int kTemperatureGpu = 0; // NVML_TEMPERATURE_GPU

    struct Utilization { // nvmlUtilization_t
      unsigned int gpu = 0;
      unsigned int memory = 0;
    };

  } // namespace

  struct Nvml::Library {
    void* handle = nullptr;
    int (*init)() = nullptr;                                 // nvmlInit_v2
    int (*shutdown)() = nullptr;                             // nvmlShutdown
    int (*device_by_address)(const char*, void**) = nullptr; // nvmlDeviceGetHandleByPciBusId_v2
    int (*utilization)(void*, Utilization*) = nullptr;       // nvmlDeviceGetUtilizationRates
    int (*temperature)(void*, int, unsigned int*) = nullptr; // nvmlDeviceGetTemperature

    // Null when the library, or one of the five functions, is not there.
    static Library* load() {
      void* handle = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
      if (handle == nullptr) {
        return nullptr;
      }
      auto* library = new Library;
      library->handle = handle;
      const auto bind = [handle](auto& function, const char* name) {
        function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(handle, name));
        return function != nullptr;
      };
      if (!bind(library->init, "nvmlInit_v2")
          || !bind(library->shutdown, "nvmlShutdown")
          || !bind(library->device_by_address, "nvmlDeviceGetHandleByPciBusId_v2")
          || !bind(library->utilization, "nvmlDeviceGetUtilizationRates")
          || !bind(library->temperature, "nvmlDeviceGetTemperature")) {
        dlclose(handle);
        delete library;
        return nullptr;
      }
      return library;
    }
  };

  Nvml::~Nvml() {
    close();
    delete library_; // The shared object itself stays loaded.
  }

  bool Nvml::open(const std::string& address) {
    if (is_open()) {
      return true;
    }
    if (library_ == nullptr) {
      library_ = Library::load();
      if (library_ == nullptr) {
        return false;
      }
    }
    if (library_->init() != kSuccess) {
      return false;
    }
    initialized_ = true;
    if (library_->device_by_address(address.c_str(), &device_) != kSuccess || device_ == nullptr) {
      close();
      return false;
    }
    return true;
  }

  void Nvml::close() {
    device_ = nullptr;
    if (initialized_) {
      library_->shutdown();
      initialized_ = false;
    }
  }

  std::optional<Nvml::Reading> Nvml::read() {
    if (!is_open()) {
      return std::nullopt;
    }
    Reading reading;
    Utilization utilization;
    if (library_->utilization(device_, &utilization) == kSuccess) {
      reading.usage = static_cast<double>(utilization.gpu);
    }
    unsigned int celsius = 0;
    if (library_->temperature(device_, kTemperatureGpu, &celsius) == kSuccess) {
      reading.temperature = static_cast<double>(celsius);
    }
    if (!reading.usage && !reading.temperature) {
      return std::nullopt;
    }
    return reading;
  }

} // namespace shelly::services
