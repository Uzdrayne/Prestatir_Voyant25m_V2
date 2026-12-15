#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using String = std::string;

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
        return !std::strcmp(key, "name") || !std::strcmp(key, "red") || !std::strcmp(key, "green")
            || !record.empty();
    }
    String getString(const char*, const char*) { return "Ancien"; }
    uint8_t getUChar(const char* key, uint8_t) { return !std::strcmp(key, "red") ? 40 : 60; }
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
