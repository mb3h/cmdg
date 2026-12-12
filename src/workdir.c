/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/workdir.c
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
//#define _POSIX_C_SOURCE 200809L /* POSIX.1-2008 strdup vdprintf
#define _POSIX_C_SOURCE 200112L /* POSIX.1-2001 strtoul readlink
#define _POSIX_C_SOURCE 199309L  * POSIX.1b-1993 nanosleep */
#include <features.h>
#include <stdint.h>

#include "workdir.h"
#include "helper/pow2_ge.h"

#include <stdio.h>
#include <stdlib.h> // exit
#include <string.h>
#include <malloc.h>
#include <unistd.h> // getpid

typedef  uint8_t u1;

#define max(a, b) ((a) > (b) ? (a) : (b))

#define FALSE 0
#define TRUE  1
///////////////////////////////////////////////////////////////
// VT100

#define VTO  "\033[0m"
#define VTRR "\033[1;31m"
#define VTGG "\033[1;32m"
#define VTYY "\033[1;33m"
#define VTBB "\033[1;34m"
#define VTMM "\033[1;35m"
#define VTCC "\033[1;36m"

///////////////////////////////////////////////////////////////
// assertion

#define assert(expr) \
	do { \
		if (! (expr)) { \
printf (VTRR "ASSERT" VTO ": " #expr " [%s]" "\n", __func__); \
			exit (-1); \
		} \
	} while (0);

#define unexpected assert

///////////////////////////////////////////////////////////////
// can't recovery

#define FATAL_ABORT exit (-1)

///////////////////////////////////////////////////////////////

static char *_plus_dup (const char *relpath)
{
char workdir_path[6 +5 +4 +1 +16]; // 5=[0-65535] 16=margin
	sprintf (workdir_path, "/proc/%d/cwd", getpid ());

static const unsigned WORKDIR_PATHLEN_GUESS_INIT = 32;
unsigned n
	= WORKDIR_PATHLEN_GUESS_INIT +strlen (relpath) +1;
	n = pow2_ge(n);
char *path_buf
	= (char *)malloc (n);
unsigned workdir_len;

	while (1) {
int result
		= readlink (workdir_path, path_buf, n);
unexpected(0 <= result)
		if (-1 == result)
			FATAL_ABORT; // PENDING: detail message
		workdir_len = (unsigned)max(result, 0); // safety

u1 not_truncated
		= (workdir_len < n) ? TRUE : FALSE;
u1 enough_to_mix
		= (workdir_len +1 +strlen (relpath) +1 <= n) ? TRUE : FALSE;
		if (not_truncated && enough_to_mix)
			break; // success (not truncated)
		n *= 2;
		path_buf = (char *)realloc (path_buf, n);
	}

	path_buf[workdir_len++] = '/';
	strcpy (path_buf +workdir_len, relpath);

	return path_buf;
}

///////////////////////////////////////////////////////////////
// readability sugar

static const READABILITY_SUGAR_WORKDIR _workdir = {
	.plus_dup = _plus_dup,
};
const READABILITY_SUGAR_WORKDIR *workdir = &_workdir;
