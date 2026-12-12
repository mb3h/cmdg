/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/iface/parser_event.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef PARSER_EVENT_H_INCLUDED__
#define PARSER_EVENT_H_INCLUDED__

struct parser_event_i {
	void (* dirty_notify) (parser_event_s *this_);
};

#endif // PARSER_EVENT_H_INCLUDED__
