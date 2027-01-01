#include "binding-hash.h"
#include "hash.h"

void PBF_Hash128(const uint8_t* key, unsigned len, uint64_t words[2]) {
	const auto hash = pbf::Hash(key, len);
	words[0] = hash.l;
	words[1] = hash.h;
}
