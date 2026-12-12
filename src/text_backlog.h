/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/text_backlog.h
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#ifndef TEXT_BACKLOG_H_INCLUDED__
#define TEXT_BACKLOG_H_INCLUDED__

// NOTE: (*1)
extern const /*u24*/ uint32_t text_backlog_rgb3to24[2][8];

// add()
typedef union {
	struct {
		uint8_t fgcl3     :3;
		uint8_t bold      :1;
		uint8_t bgcl3     :3;
		uint8_t sgr2_used :1;
	};
	uint8_t packed;
} SGR1;
typedef union {
	struct {
		uint8_t underline     :1; // PENDING: (*2)
		uint8_t fgcl_outofVGA :1;
		uint8_t bgcl_outofVGA :1;
		uint8_t padding       :5;
	};
	uint8_t packed;
} SGR2;

// get_text()
typedef union {
	struct {
		uint8_t bold      :1;
		uint8_t underline :1;
		uint8_t padding   :6;
	};
	uint8_t packed;
} SGR;

/* Readability sugar.
   Never use 'READABILITY_SUGAR_TEXT_BACKLOG' directly,
   only use 'text_backlog'. */
typedef struct {
	void (*add) (/*u10*/ uint16_t max_cols,
	             const void *showmask,
	             const uint8_t *b7to0,
	             const uint16_t *b20to8,
	             const uint8_t *sgr1_packed,
	             const uint8_t *sgr2_packed,
	             const /*u21*/ uint32_t *fgcl3to24,
	             const /*u21*/ uint32_t *bgcl3to24);
	_Bool (*get) (/*u24*/ uint32_t y,
	              /*u10*/ uint16_t x,
	              /*u10*/ uint16_t cols,
#define BPP1_C_IS_FAKE
#ifdef BPP1_C_IS_FAKE
	              /*u1*/   uint8_t *showmask,
#else
	                       uint8_t *showmask,
#endif
#undef BPP1_C_IS_FAKE
	              /*u21*/ uint32_t *unicode,
	              /*u24*/ uint32_t *fgcl24,
	              /*u24*/ uint32_t *bgcl24,
	              SGR *sgr);
	_Bool (*save) (int fd, /*u40*/ uint64_t *total_written);
} READABILITY_SUGAR_TEXT_BACKLOG;
extern const READABILITY_SUGAR_TEXT_BACKLOG *text_backlog;

#endif //ndef TEXT_BACKLOG_H_INCLUDED__

///////////////////////////////////////////////////////////////
// footnote

/* NOTE: (*1)
   is [2][8] 24bit colors assigned for 7bit SGR colors
   (fg: \033\133[1;]3[0-7]m or bg: \033\1334[0-7]m)
   [2] for bold(1;), always [0] at bg.

   PENDING: (*2)
   moving (b20to8,b7to0 -> b20to7,underline+b6to0)
   for performance by adapting with inner throughput. */
