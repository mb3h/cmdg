/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/pending/rand.h
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef RAND_H_INCLUDED__
#define RAND_H_INCLUDED__

void random_init ();
void random_add_noise (const void *src, unsigned cb);
void store_random (void *dst, unsigned cb);

#endif //def RAND_H_INCLUDED__
