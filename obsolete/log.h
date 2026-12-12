/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/log.h
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef LOG_H_INCLUDED__
# define LOG_H_INCLUDED__
# ifdef __cplusplus
extern "C" {
# endif // __cplusplus

void log_ (const char *format, ...);
void echo (const char *format, ...);

# ifdef __cplusplus
}
# endif // __cplusplus
#endif // LOG_H_INCLUDED__
