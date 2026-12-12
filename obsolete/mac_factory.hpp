/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/mac_factory.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef MAC_FACTORY_HPP_INCLUDED__
#define MAC_FACTORY_HPP_INCLUDED__

#include "iface/mac.hpp"

struct mac_i *mac_factory (struct mac *this_, const char *name);

#endif // MAC_FACTORY_HPP_INCLUDED__
