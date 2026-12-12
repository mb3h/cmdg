/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/workdir.h
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef WORKDIR_H_INCLUDED__
#define WORKDIR_H_INCLUDED__

/* Readability sugar.
   Never use 'READABILITY_SUGAR_WORKDIR' directly,
   only use 'workdir'. */
typedef struct {
	char *(*plus_dup) (const char *relpath);
} READABILITY_SUGAR_WORKDIR;
extern const READABILITY_SUGAR_WORKDIR *workdir;

#endif //ndef WORKDIR_H_INCLUDED__
