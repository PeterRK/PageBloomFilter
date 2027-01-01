// Copyright (c) 2023, Ruan Kunliang.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include <gtest/gtest.h>
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>
#include "pbf.h"
#include "pbf-c.h"
#include "hash.h"

int main(int argc,char **argv){
	testing::InitGoogleTest(&argc,argv);
	return RUN_ALL_TESTS();
}

TEST(PBF, New) {
	auto bf = NEW_BLOOM_FILTER(500, 0.01);
	ASSERT_FALSE(!bf);
	ASSERT_EQ(7, bf.way());
	ASSERT_EQ(7, bf.page_level());
	ASSERT_EQ(640, bf.data_size());
	auto p = pbf::New(500, 0.01);
	ASSERT_NE(nullptr, p);
	ASSERT_FALSE(!*p);
	ASSERT_EQ(7, p->way());
	ASSERT_EQ(7, p->page_level());
	ASSERT_EQ(640, p->data_size());
}

TEST(PBF, SmallEstimate) {
	auto bf = NEW_BLOOM_FILTER(1, 0.1);
	ASSERT_FALSE(!bf);
	ASSERT_EQ(4, bf.way());
	ASSERT_EQ(6, bf.page_level());
	ASSERT_EQ(64, bf.data_size());
	auto p = pbf::New(1, 0.1);
	ASSERT_NE(nullptr, p);
	ASSERT_FALSE(!*p);
	ASSERT_EQ(1, p->page_num());
}

TEST(PBF, OversizedEstimate) {
	EXPECT_EQ(nullptr, pbf::New(SIZE_MAX, 0.01f));
	EXPECT_TRUE(!NEW_BLOOM_FILTER(SIZE_MAX, 0.01f));
}

static std::vector<uint8_t> FromHex(const std::string& hex) {
	std::vector<uint8_t> bytes;
	bytes.reserve(hex.size() / 2);
	for (size_t i = 0; i < hex.size(); i += 2) {
		bytes.push_back(static_cast<uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
	}
	return bytes;
}

TEST(PBF, Hash128Vectors) {
#ifdef USE_AESNI_HASH
	GTEST_SKIP() << "The reference vectors use the standard hash.";
#else
	std::ifstream vectors(PBF_HASH_VECTORS);
	ASSERT_TRUE(vectors.is_open());
	std::string hex;
	while (vectors >> hex) {
		uint64_t low, high;
		ASSERT_TRUE(vectors >> std::hex >> low >> high);
		const auto key = hex == "-" ? std::vector<uint8_t>{} : FromHex(hex);
		const uint8_t empty = 0;
		const auto code = pbf::Hash(key.empty() ? &empty : key.data(), static_cast<unsigned>(key.size()));
		EXPECT_EQ(low, code.l) << hex;
		EXPECT_EQ(high, code.h) << hex;
	}
#endif
}

TEST(PBF, StableBitmapLayout) {
	auto bf = pbf::New(1, 0.01);
	ASSERT_NE(nullptr, bf);

	const std::vector<std::vector<uint8_t>> keys = {
		{0x61, 0x6c, 0x70, 0x68, 0x61},
		{0xe4, 0xb8, 0xad, 0xe6, 0x96, 0x87, 0xe9, 0x94, 0xae},
		{},
		{0x00, 0x01, 0x02, 0x03, 0xff},
	};
	const uint8_t empty_key = 0;
	for (const auto& key : keys) {
		const uint8_t* data = key.empty() ? &empty_key : key.data();
		ASSERT_TRUE(bf->set(data, static_cast<unsigned>(key.size())));
	}

	const auto expected = FromHex(
		"0000000010000000000000004000000000000000000000100100000000010000"
		"0000000200000000000000000000040000000000040000008040000000000000"
		"0000004000004180020000002000000000000100080080000000800000000010"
		"0000000080000000000000000000410000800040000000800000000000002000");
	ASSERT_EQ(expected.size(), bf->data_size());
#ifdef USE_AESNI_HASH
	GTEST_SKIP() << "The reference bitmap uses the standard hash.";
#else
	EXPECT_TRUE(std::equal(expected.begin(), expected.end(), bf->data()));
#endif
}

TEST(PBF, EmptyKey) {
	auto bf = pbf::New(1, 0.01);
	ASSERT_NE(nullptr, bf);
	EXPECT_TRUE(bf->set(nullptr, 0));
	EXPECT_TRUE(bf->test(nullptr, 0));
	EXPECT_FALSE(bf->set(nullptr, 1));
	EXPECT_FALSE(bf->test(nullptr, 1));
}

TEST(PBF, CApiEmptyKey) {
	std::vector<uint8_t> data(128);
	EXPECT_TRUE(PBF7_Set(data.data(), 7, 1, nullptr, 0));
	EXPECT_TRUE(PBF7_Test(data.data(), 7, 1, nullptr, 0));
	EXPECT_FALSE(PBF7_Set(data.data(), 7, 1, nullptr, 1));
	EXPECT_FALSE(PBF7_Test(data.data(), 7, 1, nullptr, 1));
}

static bool CApiSet(unsigned way, void* space, unsigned page_level, unsigned page_num,
						const void* key, unsigned len) {
	switch (way) {
		case 4: return PBF4_Set(space, page_level, page_num, key, len);
		case 5: return PBF5_Set(space, page_level, page_num, key, len);
		case 6: return PBF6_Set(space, page_level, page_num, key, len);
		case 7: return PBF7_Set(space, page_level, page_num, key, len);
		case 8: return PBF8_Set(space, page_level, page_num, key, len);
	}
	return false;
}

static bool CApiTest(unsigned way, const void* space, unsigned page_level, unsigned page_num,
						 const void* key, unsigned len) {
	switch (way) {
		case 4: return PBF4_Test(space, page_level, page_num, key, len);
		case 5: return PBF5_Test(space, page_level, page_num, key, len);
		case 6: return PBF6_Test(space, page_level, page_num, key, len);
		case 7: return PBF7_Test(space, page_level, page_num, key, len);
		case 8: return PBF8_Test(space, page_level, page_num, key, len);
	}
	return false;
}

template <unsigned N>
static void CheckKeyBoundaries() {
	const unsigned lengths[] = {0, 1, 3, 4, 7, 8, 11, 12, 15, 16, 31, 32, 33, 64};
	constexpr unsigned page_level = 7;
	constexpr unsigned page_num = 1;
	constexpr size_t bitmap_size = size_t{page_num} << page_level;

	for (unsigned len : lengths) {
		for (unsigned offset = 0; offset < 8; offset++) {
			SCOPED_TRACE(testing::Message() << "way=" << N << ", len=" << len
											 << ", offset=" << offset);
			std::vector<uint8_t> storage(static_cast<size_t>(len) + 8);
			uint8_t* key = storage.data() + offset;
			for (unsigned i = 0; i < len; i++) {
				key[i] = static_cast<uint8_t>((i * 37U + len * 11U) & 0xffU);
			}

			pbf::PageBloomFilter<N> direct(page_level, page_num);
			auto dynamic = pbf::New(N, page_level, page_num);
			std::vector<uint8_t> c_bitmap(bitmap_size);
			ASSERT_FALSE(!direct);
			ASSERT_NE(nullptr, dynamic);

			ASSERT_TRUE(direct.set(key, len));
			ASSERT_TRUE(dynamic->set(key, len));
			ASSERT_TRUE(CApiSet(N, c_bitmap.data(), page_level, page_num, key, len));
			EXPECT_TRUE(direct.test(key, len));
			EXPECT_TRUE(dynamic->test(key, len));
			EXPECT_TRUE(CApiTest(N, c_bitmap.data(), page_level, page_num, key, len));
			EXPECT_TRUE(std::equal(direct.data(), direct.data() + bitmap_size, dynamic->data()));
			EXPECT_TRUE(std::equal(direct.data(), direct.data() + bitmap_size, c_bitmap.begin()));

			direct.clear();
			dynamic->clear();
			std::fill(c_bitmap.begin(), c_bitmap.end(), 0);
			EXPECT_FALSE(direct.test(key, len));
			EXPECT_FALSE(dynamic->test(key, len));
			EXPECT_FALSE(CApiTest(N, c_bitmap.data(), page_level, page_num, key, len));
		}
	}
}

TEST(PBF, KeyLengthAndAlignmentBoundaries) {
	CheckKeyBoundaries<4>();
	CheckKeyBoundaries<5>();
	CheckKeyBoundaries<6>();
	CheckKeyBoundaries<7>();
	CheckKeyBoundaries<8>();
}

TEST(PBF, RestoreRejectsInvalidBitmapSize) {
	std::vector<uint8_t> data(129);
	EXPECT_EQ(nullptr, pbf::New(7, 7, data.data(), data.size(), 0));
	EXPECT_EQ(nullptr, pbf::New(7, 7, nullptr, 128, 0));
	EXPECT_EQ(nullptr, pbf::New(7, 7, data.data(), 0, 0));
	EXPECT_EQ(nullptr, pbf::New(4, 6, pbf::kMaxPageNum));
}

template <typename Word, size_t D, size_t V>
void CheckDivisors(const Word (&divisors)[D], const Word (&values)[V]) {
	for (Word divisor : divisors) {
		pbf::Divisor<Word> fast(divisor);
		for (Word value : values) {
			ASSERT_EQ(static_cast<Word>(value / divisor), fast.div(value));
			ASSERT_EQ(static_cast<Word>(value % divisor), fast.mod(value));
		}
	}
}

TEST(PBF, SoftDivide) {
	const uint8_t divisors8[] = {1, 2, 3, 7, 127, 251, 255};
	const uint8_t values8[] = {0, 1, 2, 7, 63, 127, 128, 251, 254, 255};
	CheckDivisors(divisors8, values8);

	const uint16_t divisors16[] = {1, 2, 3, 255, 256, 257, 65521, 65535};
	const uint16_t values16[] = {0, 1, 2, 255, 256, 257, 32767, 32768, 65534, 65535};
	CheckDivisors(divisors16, values16);

	const uint32_t divisors32[] = {1U, 2U, 3U, 65535U, 65536U, 65537U, 0x7fffffffU, 0xfffffffbU, 0xffffffffU};
	const uint32_t values32[] = {0U, 1U, 2U, 65535U, 65536U, 65537U, 0x7fffffffU, 0x80000000U, 0xfffffffeU, 0xffffffffU};
	CheckDivisors(divisors32, values32);
}

template <unsigned N>
void DoTest() {
	pbf::PageBloomFilter<N> bf(7, 3);
	ASSERT_FALSE(!bf);
	ASSERT_GE(bf.capacity(), 384);

	for (uint64_t i = 0; i < 200; i++) {
		ASSERT_TRUE(bf.set(reinterpret_cast<const uint8_t*>(&i), 8));
	}
	ASSERT_EQ(bf.unique_cnt(), 200);

	for (uint64_t i = 0; i < 200; i++) {
		ASSERT_TRUE(bf.test(reinterpret_cast<const uint8_t*>(&i), 8));
	}
	for (uint64_t i = 200; i < 400; i++) {
		ASSERT_FALSE(bf.test(reinterpret_cast<const uint8_t*>(&i), 8));
	}
}

TEST(PBF, X8) { DoTest<8>(); }
TEST(PBF, X7) { DoTest<7>(); }
TEST(PBF, X6) { DoTest<6>(); }
TEST(PBF, X5) { DoTest<5>(); }
TEST(PBF, X4) { DoTest<4>(); }

TEST(PBF, Copy) {
	auto bf = pbf::New(500, 0.01);
	for (uint64_t i = 0; i < 200; i++) {
		ASSERT_TRUE(bf->set(reinterpret_cast<const uint8_t*>(&i), 8));
	}
	auto copy = pbf::New(bf->way(), bf->page_level(), bf->data(), bf->data_size(), bf->unique_cnt());
	for (uint64_t i = 0; i < 200; i++) {
		ASSERT_TRUE(copy->test(reinterpret_cast<const uint8_t*>(&i), 8));
	}
	for (uint64_t i = 200; i < 400; i++) {
		ASSERT_TRUE(copy->set(reinterpret_cast<const uint8_t*>(&i), 8));
	}
	for (uint64_t i = 200; i < 400; i++) {
		ASSERT_FALSE(bf->test(reinterpret_cast<const uint8_t*>(&i), 8));
	}
}
