/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/iface/conn.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef CONN_HPP_INCLUDED__
#define CONN_HPP_INCLUDED__

struct conn_i {
	// IUnknown
	void (*release) (void *this_);
	// IFileDescriptor
	_Bool (*connect) (void *this_, uint16_t ws_col, uint16_t ws_row);
	int (*write) (void *this_, const void *buf, unsigned cb);
	int (*read) (void *this_, void *buf, unsigned cb);
};

#endif // CONN_HPP_INCLUDED__
