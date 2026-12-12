/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/unicode.h
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef UNICODE_H_INCLUDED__
#define UNICODE_H_INCLUDED__

//#include <wchar.h> // wchar_t

int wcwidth_bugfix (wchar_t c);
/*u21*/ uint32_t u21from (uint32_t utf8);

#endif // UNICODE_H_INCLUDED__
