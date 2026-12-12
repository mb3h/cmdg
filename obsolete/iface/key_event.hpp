/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/iface/key_event.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef KEY_EVENT_H_INCLUDED__
#define KEY_EVENT_H_INCLUDED__

struct key_event_i {
	int (* on_key) (key_event_s *this_, const char *buf, unsigned cb);
};

#endif // KEY_EVENT_H_INCLUDED__
