#pragma once

#include <stddef.h>
#include <stdint.h>

namespace prestatir {

struct EmbeddedAsset {
    const char* path;
    const char* contentType;
    const uint8_t* data;
    size_t size;
    const uint8_t* gzipData;
    size_t gzipSize;
    const char* etag;
    const char* versionedPath;
};

extern const EmbeddedAsset embeddedAssets[];
extern const size_t embeddedAssetCount;

} // namespace prestatir
