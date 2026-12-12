/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/image_backlog.h
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef IMAGE_BACKLOG_H_INCLUDED__
#define IMAGE_BACKLOG_H_INCLUDED__

/* Readability sugar.
   Never use 'READABILITY_SUGAR_IMAGE_BACKLOG' directly,
   only use 'image_backlog'. */
typedef struct {
	void (*set_grid) (uint8_t width, uint8_t height);
	void (*setpos) (/*u10*/ uint16_t x_grid,
	                /*u24*/ uint32_t y_grid);
	unsigned (*write) (const void *buf_, unsigned len);
	_Bool (*tellpos) (/*u10*/ uint16_t *x_grid,
	                  /*u24*/ uint32_t *y_grid,
	                  /*u10*/ uint16_t *width_grid,
	                          uint16_t *height_grid);
	_Bool (*clip_from) (/*u10*/ uint16_t x_grid,
	                    /*u24*/ uint32_t y_grid,
	                    /*u24*/ uint32_t xy_not_enough_cl24,
	                    void *bpp24_image);
	void (*save) (int fd);
} READABILITY_SUGAR_IMAGE_BACKLOG;
extern const READABILITY_SUGAR_IMAGE_BACKLOG *image_backlog;

#endif //ndef IMAGE_BACKLOG_H_INCLUDED__
