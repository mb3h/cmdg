/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/obsolete/cipher_factory.hpp
 *
 * Copyright (C) 2014-2015, 2019-2023  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef CIPHER_FACTORY_HPP_INCLUDED__
#define CIPHER_FACTORY_HPP_INCLUDED__

#include "iface/cipher.hpp"

struct cipher_i *cipher_factory (struct cipher *this_, const char *name);

#endif // CIPHER_FACTORY_HPP_INCLUDED__
