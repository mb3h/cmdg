/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/ext2.h
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef EXT2_H_INCLUDED__
#define EXT2_H_INCLUDED__

#define EXT2_ENUM_STOP     0
#define EXT2_ENUM_CONTINUE 1

/* Readability sugar.
   Never use 'READABILITY_SUGAR_EXT2' directly,
   only use 'ext2'. */
typedef struct {
	void (*authoring) (int fd,
	                   uint32_t s_wtime,
	                   /*u1*/ uint8_t (*enumerate) (const void **s,
	                                                unsigned *n,
	                                                const char **path,
	                                                uint32_t *i_ctime,
	                                                void *priv),
	                   void *priv);
} READABILITY_SUGAR_EXT2;
extern const READABILITY_SUGAR_EXT2 *ext2;

#endif // EXT2_H_INCLUDED__
