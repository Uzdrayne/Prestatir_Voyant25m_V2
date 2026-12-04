#include "DeviceSettings.h"

#include <string.h>

namespace prestatir {

bool validBrightnessPercent(uint32_t percent) {
    return percent >= minBrightnessPercent && percent <= maxBrightnessPercent;
}

bool validDeviceName(const char* name) {
    if (!name) return false;
    const size_t length = strlen(name);
    if (length == 0 || length > maxDeviceNameBytes) return false;
    size_t characters = 0;
    for (size_t i = 0; i < length;) {
        const uint8_t lead = static_cast<uint8_t>(name[i]);
        size_t width = 0;
        if (lead < 0x20 || lead == 0x7f) return false;
        if (lead < 0x80) width = 1;
        else if (lead >= 0xc2 && lead <= 0xdf) width = 2;
        else if (lead >= 0xe0 && lead <= 0xef) width = 3;
        else if (lead >= 0xf0 && lead <= 0xf4) width = 4;
        else return false;
        if (i + width > length) return false;
        for (size_t j = 1; j < width; ++j) {
            if ((static_cast<uint8_t>(name[i + j]) & 0xc0) != 0x80) return false;
        }
        i += width;
        if (++characters > maxDeviceNameCharacters) return false;
    }
    return true;
}

uint8_t scaleLevel(uint8_t level, uint8_t percent) {
    if (level == 0) return 0;
    const uint32_t scaled = (static_cast<uint32_t>(level) * percent + 50) / 100;
    if (scaled > 255) return 255;
    return scaled == 0 ? 1 : static_cast<uint8_t>(scaled);
}

uint8_t deviceNameChecksum(const char* name) {
    uint32_t hash = 2166136261UL;
    for (const char* c = name; *c; ++c) {
        hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619UL;
    }
    return static_cast<uint8_t>(hash ^ (hash >> 8) ^ (hash >> 16) ^ (hash >> 24));
}

} // namespace prestatir
