/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/iface/menu_event.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef MENU_EVENT_H_INCLUDED__
#define MENU_EVENT_H_INCLUDED__

struct menu_event_i {
	void (* on_test) (menu_event_s *this_, GtkWidget *da);
};

#endif // MENU_EVENT_H_INCLUDED__
