/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/pending/sha1.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef SHA1_HPP_INCLUDED__
#define SHA1_HPP_INCLUDED__

void sha1 (const void *input, unsigned len, uint8_t output[20]);
void sha1_core (uint32_t digest[5], const uint8_t input[64]);
struct sha1 {
	uint8_t priv[256];
};
void sha1_init (struct sha1 *ctx, unsigned len);
void sha1_update (struct sha1 *ctx, const void *input, unsigned len);
void sha1_finish (struct sha1 *ctx, uint8_t output[20]);

struct sha1_hmac {
	uint8_t priv[256];
};
void sha1_hmac_init (struct sha1_hmac *ctx, unsigned len, const void *key, unsigned keylen);
void sha1_hmac_update (struct sha1_hmac *ctx, const void *input, unsigned len);
void sha1_hmac_finish (struct sha1_hmac *ctx, uint8_t output[20]);

#endif // SHA1_HPP_INCLUDED__
