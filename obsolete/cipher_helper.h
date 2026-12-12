/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/cipher_helper.h
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef CIPHER_HELPER_H_INCLUDED__
#define CIPHER_HELPER_H_INCLUDED__

#define CIPHER_TYPE_AES256_CBC 1
// PENDING: other type support

unsigned cipher_align_from_type (unsigned cipher_type);

#endif // CIPHER_HELPER_H_INCLUDED__
