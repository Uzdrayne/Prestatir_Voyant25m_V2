#pragma once

#include <ESPAsyncWebServer.h>
#include <atomic>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

namespace prestatir {

class OtaUpdate {
public:
    void begin(AsyncWebServer& server, const String& mac, uint32_t boot);
    bool enterLoop();
    void leaveLoop(bool available);
    bool active() const;
    static const char* version();

private:
    enum class State { Processing, Blocked, Ready, Writing, Rebooting };
    std::atomic<State> state_{State::Blocked};
    String mac_;
    uint32_t boot_ = 0;
    uint32_t rebootMs_ = 0;

    // The HTTP callbacks execute on the AsyncTCP task, never on the Arduino loop.
    AsyncWebServerRequest* owner_ = nullptr;
    const esp_partition_t* partition_ = nullptr;
    esp_ota_handle_t handle_ = 0;
    mbedtls_sha256_context hash_{};
    size_t received_ = 0;
    uint8_t header_[180]{};
    const char* start(size_t total);
    void body(AsyncWebServerRequest* request, uint8_t* data, size_t length, size_t index, size_t total);
    void finish(AsyncWebServerRequest* request);
    void abortUpload();
    void fail(AsyncWebServerRequest* request, const char* reason);
};

} // namespace prestatir
