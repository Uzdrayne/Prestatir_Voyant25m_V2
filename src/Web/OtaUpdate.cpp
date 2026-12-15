#include "OtaUpdate.h"

#include <mbedtls/pk.h>
#include "OtaBuild.h"

namespace prestatir {
namespace {
constexpr size_t manifestSize = 108;
constexpr char errorKey[] = "ota-error";

bool validSignature(const uint8_t* header) {
    const auto* signature = header + manifestSize;
    const size_t size = 2U + signature[1];
    if (signature[0] != 0x30 || size > 72) return false;
    for (size_t i = size; i < 72; ++i) if (signature[i]) return false;
    uint8_t digest[32];
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    const bool valid = mbedtls_sha256_ret(header, manifestSize, digest, 0) == 0
        && mbedtls_pk_parse_public_key(&key, otaPublicKey, sizeof(otaPublicKey)) == 0
        && mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest, sizeof(digest), signature, size) == 0;
    mbedtls_pk_free(&key);
    return valid;
}
}

const char* OtaUpdate::version() {
    return otaVersion;
}

bool OtaUpdate::active() const {
    const auto current = state_.load();
    return current == State::Writing || current == State::Rebooting;
}

bool OtaUpdate::enterLoop() {
    auto current = state_.load();
    while (current == State::Ready || current == State::Blocked) {
        if (state_.compare_exchange_strong(current, State::Processing)) return true;
    }
    if (current == State::Rebooting && millis() - rebootMs_ >= 1500U) ESP.restart();
    return false;
}

void OtaUpdate::leaveLoop(bool available) {
    state_ = available ? State::Ready : State::Blocked;
}

void OtaUpdate::begin(AsyncWebServer& server, const String& mac, uint32_t boot) {
    mac_ = mac;
    boot_ = boot;
    server.on("/api/ota", HTTP_GET, [this](AsyncWebServerRequest* request) {
        const auto* next = esp_ota_get_next_update_partition(nullptr);
        String json = "{\"version\":\"" + String(otaVersion) + "\",\"build\":\"" + otaStamp
            + "\",\"profile\":\"" + otaProfile + "\",\"capacity\":" + String(next ? next->size : 0)
            + ",\"self\":\"" + mac_ + "\",\"bootId\":" + String(boot_)
            + ",\"active\":" + (active() ? "true" : "false") + "}";
        auto* response = request->beginResponse(200, "application/json", json);
        response->addHeader("Cache-Control", "no-store");
        request->send(response);
    });
    server.on("/api/ota", HTTP_POST, [this](AsyncWebServerRequest* request) {
        finish(request);
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
        body(request, data, len, index, total);
    });
}

const char* OtaUpdate::start(size_t total) {
    uint32_t imageSize;
    memcpy(&imageSize, header_ + 72, sizeof(imageSize));
    if (memcmp(header_, "PTOTA001", 8) || imageSize != total - sizeof(header_)) return "format";
    if (memcmp(header_ + 8, otaProfile, sizeof(otaProfile))) return "profile";
    if (!validSignature(header_)) return "signature";
    if (memcmp(header_ + 56, otaStamp, 16) <= 0) return "not-newer";
    partition_ = esp_ota_get_next_update_partition(nullptr);
    if (!partition_ || imageSize > partition_->size) return "capacity";

    // Claim only between two complete iterations, after command and radio processing.
    for (unsigned attempt = 0; ; ++attempt) {
        auto expected = State::Ready;
        if (state_.compare_exchange_strong(expected, State::Writing)) break;
        if (expected != State::Processing || attempt == 20) return "busy";
        delay(1);
    }
    mbedtls_sha256_init(&hash_);
    if (mbedtls_sha256_starts_ret(&hash_, 0) != 0) return "hash";
    if (esp_ota_begin(partition_, OTA_WITH_SEQUENTIAL_WRITES, &handle_) != ESP_OK) return "flash";
    return nullptr;
}

void OtaUpdate::abortUpload() {
    if (handle_ && esp_ota_abort(handle_) != ESP_OK) Serial.println("ERROR: OTA abort failed");
    handle_ = 0;
    owner_ = nullptr;
    mbedtls_sha256_free(&hash_);
    if (state_ == State::Writing) state_ = State::Blocked;
}

void OtaUpdate::fail(AsyncWebServerRequest* request, const char* reason) {
    Serial.printf("OTA refused: %s\n", reason);
    request->setAttribute(errorKey, reason);
    if (owner_ == request) abortUpload();
}

void OtaUpdate::body(AsyncWebServerRequest* request, uint8_t* data, size_t length, size_t index, size_t total) {
    if (request->hasAttribute(errorKey)) return;
    if (!index) {
        if (owner_ || active()) return fail(request, "busy");
        if (request->header("X-Prestatir-Target") != mac_ + "/" + String(boot_)) return fail(request, "target");
        if (request->contentType() != "application/octet-stream" || total <= sizeof(header_)
            || request->hasHeader("Transfer-Encoding")) return fail(request, "format");
        if ((request->hasHeader("Origin") && request->header("Origin") != "http://" + request->host())
            || request->header("Sec-Fetch-Site") == "cross-site") return fail(request, "origin");
        owner_ = request;
        received_ = 0;
        request->client()->setRxTimeout(20);
        request->onDisconnect([this, request]() {
            if (owner_ == request) fail(request, "interrupted");
        });
    }
    if (owner_ != request || index != received_ || index > total || length > total - index)
        return fail(request, "format");
    received_ += length;
    if (index < sizeof(header_)) {
        const size_t count = std::min(length, sizeof(header_) - index);
        memcpy(header_ + index, data, count);
        if (received_ < sizeof(header_)) return;
        if (const char* error = start(total)) return fail(request, error);
        data += count;
        length -= count;
    }
    if (length && (mbedtls_sha256_update_ret(&hash_, data, length) != 0
        || esp_ota_write(handle_, data, length) != ESP_OK)) fail(request, "flash");
}

void OtaUpdate::finish(AsyncWebServerRequest* request) {
    if (!request->hasAttribute(errorKey)) {
        uint8_t digest[32];
        if (owner_ != request || !handle_ || received_ != request->contentLength()) fail(request, "format");
        else if (mbedtls_sha256_finish_ret(&hash_, digest) != 0 || memcmp(digest, header_ + 76, 32))
            fail(request, "hash");
        else {
            const auto result = esp_ota_end(handle_);
            handle_ = 0;
            if (result != ESP_OK) fail(request, "image");
            else if (esp_ota_set_boot_partition(partition_) != ESP_OK) fail(request, "boot");
            else {
                mbedtls_sha256_free(&hash_);
                owner_ = nullptr;
                rebootMs_ = millis();
                state_ = State::Rebooting;
                request->send(202, "application/json", "{\"rebooting\":true}");
                return;
            }
        }
    }
    const String& reason = request->getAttribute(errorKey);
    request->send(reason == "busy" ? 409 : 400, "application/json", "{\"error\":\"" + reason + "\"}");
}

} // namespace prestatir
