#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Internal binding entry point for checking the two native hash words.
void PBF_Hash128(const uint8_t* key, unsigned len, uint64_t words[2]);

#ifdef __cplusplus
}
#endif
