#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

struct TestSerial {
    void println(const char* line) { std::puts(line); }
};
extern TestSerial Serial;

struct Preferences {
    static std::vector<uint8_t> record;
    static bool failWrite;

    bool begin(const char*, bool) { return true; }
    void end() {}
    bool isKey(const char* key) {
        return !std::strcmp(key, "settings-v1") && !record.empty();
    }
    size_t getBytes(const char*, void* output, size_t size) {
        if (record.empty() || record.size() > size) return 0;
        std::memcpy(output, record.data(), record.size());
        return record.size();
    }
    size_t putBytes(const char*, const void* input, size_t size) {
        if (failWrite) return 0;
        const auto* bytes = static_cast<const uint8_t*>(input);
        record.assign(bytes, bytes + size);
        return size;
    }
};
