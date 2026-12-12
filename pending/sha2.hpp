/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/pending/sha2.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef SHA2_HPP_INCLUDED__
#define SHA2_HPP_INCLUDED__

struct sha256 {
	uint8_t priv[256];
};
void sha256_init (struct sha256 *ctx, unsigned len);
void sha256_update (struct sha256 *ctx, const void *input, unsigned len);
void sha256_finish (struct sha256 *ctx, uint8_t *output);

#endif //ndef SHA2_HPP_INCLUDED__
