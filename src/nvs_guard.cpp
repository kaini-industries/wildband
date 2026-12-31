#include "nvs_guard.h"
#include <nvs_flash.h>
#include <atomic>

namespace {
std::atomic<bool> ready{false};
}

bool wb::nvsReady() { return ready.load(); }

// initArduino runs before setup(). In the pinned core two statuses request
// an erase of the entire shared partition. Send those through its ordinary
// failure path instead. All other callers still see success or a failure.
extern "C" esp_err_t __real_nvs_flash_init();
extern "C" esp_err_t __wrap_nvs_flash_init() {
    const esp_err_t result = __real_nvs_flash_init();
    ready.store(result == ESP_OK);
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND)
        return ESP_FAIL;
    return result;
}
