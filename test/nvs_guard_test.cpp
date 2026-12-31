#include "nvs_guard.h"
#include <nvs_flash.h>
#include <array>
#include <cassert>
#include <cstdio>

static esp_err_t status;
static int calls;
extern "C" esp_err_t __real_nvs_flash_init() { ++calls; return status; }
extern "C" esp_err_t __wrap_nvs_flash_init();

int main() {
    assert(!wb::nvsReady());
    const std::array<int,3> original{21,22,777}; // two saves and an unrelated key
    auto nvs = original;
    for (auto error : {ESP_OK, ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NEW_VERSION_FOUND,
                       0x101, ESP_OK}) {
        calls = 0;
        status = error;
        const auto result = __wrap_nvs_flash_init();
        // The format condition in Arduino's esp32-hal-misc.c initArduino.
        if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND)
            nvs.fill(0);
        assert(nvs == original && calls == 1);
        assert(wb::nvsReady() == (error == ESP_OK));
        assert(result == ((error == ESP_OK || error == 0x101) ? error : ESP_FAIL));
    }
    std::puts("NVS startup guard passed, both format triggers, ordinary failure and healthy boots.");
}
