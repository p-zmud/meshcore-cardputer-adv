#pragma once
#include <stddef.h>
#include <stdint.h>

namespace web {
extern const uint8_t PAGE[]; // gzip
extern const size_t PAGE_SIZE;
extern const char POLICY[]; // only this very script and style may run
} // namespace web
