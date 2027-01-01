/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "sha256.hpp"

#include <array>
#include <cstdint>

namespace overlay {

namespace {

using Block = std::array<uint32_t, 8>;

const uint32_t ROUNDS[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

const Block START = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

uint32_t rotate(uint32_t value, int bits)
{
	return (value >> bits) | (value << (32 - bits));
}

/* schedule — 64 слова раунда из 64 байтов куска. */
std::array<uint32_t, 64> schedule(const unsigned char *chunk)
{
	std::array<uint32_t, 64> words = {};

	for (size_t i = 0; i < 16; i++) {
		words[i] = static_cast<uint32_t>(chunk[i * 4]) << 24 | static_cast<uint32_t>(chunk[i * 4 + 1]) << 16 |
			   static_cast<uint32_t>(chunk[i * 4 + 2]) << 8 | static_cast<uint32_t>(chunk[i * 4 + 3]);
	}

	for (size_t i = 16; i < 64; i++) {
		uint32_t low = rotate(words[i - 15], 7) ^ rotate(words[i - 15], 18) ^ (words[i - 15] >> 3);
		uint32_t high = rotate(words[i - 2], 17) ^ rotate(words[i - 2], 19) ^ (words[i - 2] >> 10);

		words[i] = words[i - 16] + low + words[i - 7] + high;
	}

	return words;
}

/* compress — один кусок в 64 байта поверх состояния. */
void compress(Block &state, const unsigned char *chunk)
{
	std::array<uint32_t, 64> words = schedule(chunk);
	Block work = state;

	for (size_t i = 0; i < 64; i++) {
		uint32_t sum_e = rotate(work[4], 6) ^ rotate(work[4], 11) ^ rotate(work[4], 25);
		uint32_t choice = (work[4] & work[5]) ^ (~work[4] & work[6]);
		uint32_t first = work[7] + sum_e + choice + ROUNDS[i] + words[i];
		uint32_t sum_a = rotate(work[0], 2) ^ rotate(work[0], 13) ^ rotate(work[0], 22);
		uint32_t major = (work[0] & work[1]) ^ (work[0] & work[2]) ^ (work[1] & work[2]);

		work = {first + sum_a + major, work[0], work[1], work[2], work[3] + first, work[4], work[5], work[6]};
	}

	for (size_t i = 0; i < 8; i++) {
		state[i] += work[i];
	}
}

/* tail — последние байты, единичный бит, нули и длина в битах: один или два куска. */
std::string tail(const std::string &bytes)
{
	size_t whole = bytes.size() - bytes.size() % 64;
	std::string rest = bytes.substr(whole);
	uint64_t bits = static_cast<uint64_t>(bytes.size()) * 8;

	rest.push_back(static_cast<char>(0x80));

	while (rest.size() % 64 != 56) {
		rest.push_back('\0');
	}

	for (int shift = 56; shift >= 0; shift -= 8) {
		rest.push_back(static_cast<char>((bits >> shift) & 0xff));
	}

	return rest;
}

} // namespace

std::string sha256_hex(const std::string &bytes)
{
	const char *const digits = "0123456789abcdef";
	Block state = START;
	size_t whole = bytes.size() - bytes.size() % 64;
	std::string last = tail(bytes);

	for (size_t at = 0; at < whole; at += 64) {
		compress(state, reinterpret_cast<const unsigned char *>(bytes.data() + at));
	}

	for (size_t at = 0; at < last.size(); at += 64) {
		compress(state, reinterpret_cast<const unsigned char *>(last.data() + at));
	}

	std::string hex;

	for (uint32_t word : state) {
		for (int shift = 28; shift >= 0; shift -= 4) {
			hex.push_back(digits[(word >> shift) & 0xf]);
		}
	}

	return hex;
}

} // namespace overlay
