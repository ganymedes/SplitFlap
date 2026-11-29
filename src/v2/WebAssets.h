#pragma once

#include <stddef.h>
#include <stdint.h>

// The web page from web/, gzipped into flash by tools/embed_web.py, which
// writes WebAssets.cpp (generated, not in git) before every build.
struct WebAsset {
  const char* path;
  const char* mime;
  const uint8_t* data;  // gzip, in PROGMEM
  size_t size;
};

extern const WebAsset kWebAssets[];
extern const size_t kWebAssetCount;
