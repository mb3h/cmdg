/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/iface/idle_event.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef IDLE_EVENT_H_INCLUDED__
#define IDLE_EVENT_H_INCLUDED__

struct idle_event_i {
	_Bool (* on_idle) (idle_event_s *this_);
};

#endif // IDLE_EVENT_H_INCLUDED__
