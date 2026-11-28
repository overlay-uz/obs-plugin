/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "sha256.hpp"

#include <array>
#include <cstdint>

namespace overlay {

namespace {

using Words = std::array<uint32_t, 8>;

const size_t BLOCK = 64;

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

uint32_t rotate(uint32_t value, int bits)
{
	return (value >> bits) | (value << (32 - bits));
}

/* schedule — 64 слова раунда из блока в 64 байта. */
std::array<uint32_t, 64> schedule(const unsigned char *block)
{
	std::array<uint32_t, 64> words = {};

	for (size_t i = 0; i < 16; i++) {
		words[i] = (uint32_t(block[i * 4]) << 24) | (uint32_t(block[i * 4 + 1]) << 16) |
			   (uint32_t(block[i * 4 + 2]) << 8) | uint32_t(block[i * 4 + 3]);
	}

	for (size_t i = 16; i < 64; i++) {
		uint32_t sigma0 = rotate(words[i - 15], 7) ^ rotate(words[i - 15], 18) ^ (words[i - 15] >> 3);
		uint32_t sigma1 = rotate(words[i - 2], 17) ^ rotate(words[i - 2], 19) ^ (words[i - 2] >> 10);

		words[i] = words[i - 16] + sigma0 + words[i - 7] + sigma1;
	}

	return words;
}

/* compress — один блок поверх состояния. */
void compress(Words &state, const unsigned char *block)
{
	std::array<uint32_t, 64> words = schedule(block);
	Words work = state;

	for (size_t i = 0; i < 64; i++) {
		uint32_t sigma1 = rotate(work[4], 6) ^ rotate(work[4], 11) ^ rotate(work[4], 25);
		uint32_t choice = (work[4] & work[5]) ^ (~work[4] & work[6]);
		uint32_t first = work[7] + sigma1 + choice + ROUNDS[i] + words[i];
		uint32_t sigma0 = rotate(work[0], 2) ^ rotate(work[0], 13) ^ rotate(work[0], 22);
		uint32_t majority = (work[0] & work[1]) ^ (work[0] & work[2]) ^ (work[1] & work[2]);

		work = {first + sigma0 + majority, work[0], work[1], work[2],
			work[3] + first,           work[4], work[5], work[6]};
	}

	for (size_t i = 0; i < 8; i++) {
		state[i] += work[i];
	}
}

/* padded — сообщение с единичным битом, нулями и длиной в битах: длина кратна 64. */
std::string padded(const std::string &bytes)
{
	std::string message = bytes;
	uint64_t bits = uint64_t(bytes.size()) * 8;

	message.push_back(static_cast<char>(0x80));

	while (message.size() % BLOCK != BLOCK - 8) {
		message.push_back('\0');
	}

	for (int shift = 56; shift >= 0; shift -= 8) {
		message.push_back(static_cast<char>((bits >> shift) & 0xff));
	}

	return message;
}

} // namespace

std::string sha256(const std::string &bytes)
{
	Words state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
	std::string message = padded(bytes);
	const unsigned char *data = reinterpret_cast<const unsigned char *>(message.data());

	for (size_t offset = 0; offset < message.size(); offset += BLOCK) {
		compress(state, data + offset);
	}

	std::string digest;

	for (uint32_t word : state) {
		for (int shift = 24; shift >= 0; shift -= 8) {
			digest.push_back(static_cast<char>((word >> shift) & 0xff));
		}
	}

	return digest;
}

std::string hmac_sha256(const std::string &key, const std::string &message)
{
	std::string block_key = key.size() > BLOCK ? sha256(key) : key;

	block_key.resize(BLOCK, '\0');

	std::string inner(BLOCK, '\0');
	std::string outer(BLOCK, '\0');

	for (size_t i = 0; i < BLOCK; i++) {
		inner[i] = static_cast<char>(block_key[i] ^ 0x36);
		outer[i] = static_cast<char>(block_key[i] ^ 0x5c);
	}

	return sha256(outer + sha256(inner + message));
}

std::string hex(const std::string &bytes)
{
	const char *digits = "0123456789abcdef";
	std::string text;

	for (unsigned char byte : bytes) {
		text.push_back(digits[byte >> 4]);
		text.push_back(digits[byte & 0x0f]);
	}

	return text;
}

} // namespace overlay
