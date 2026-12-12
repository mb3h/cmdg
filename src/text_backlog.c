/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/text_backlog.c
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
//#include <features.h>
#include <endian.h>
#include <stdint.h>

#include "text_backlog.h"
#include "helper/pow2_ge.h"
#include "memory_usage.h"
#include "bpp1.h"

#include <stdbool.h>
#include <stddef.h> // offsetof
#include <stdio.h>
#include <stdlib.h> // exit
#include <memory.h>
#include <errno.h>
#include <unistd.h> // write
typedef uint32_t u32, u21, u24;
typedef  uint8_t u8, u1, u2;
typedef uint16_t u16, u10, u14;
typedef uint64_t u40;

#define min(a, b) ((a) < (b) ? (a) : (b))
#define usizeof(x) (unsigned)sizeof(x) // part of 64bit supports.
#define uoffsetof(x,a) (unsigned)offsetof(x,a) // part of 64bit supports.
//#define PADDING(a,x)    ((a) -1 - ((x) +(a) -1) % (a))
//#define ALIGN(a,x) ((x) +(a) -1 - ((x) +(a) -1) % (a))

#define RGB24(r,g,b) (0xff0000 & (r) << 16 \
                    | 0x00ff00 & (g) << 8 \
                    | 0x0000ff & (b))
#define MONO(w) RGB24(w,w,w)

#define FALSE 0
#define TRUE  1
///////////////////////////////////////////////////////////////
// readability

#define _rgb3to24 text_backlog_rgb3to24

///////////////////////////////////////////////////////////////
// VT100

#define VTO  "\033[0m"
#define VTRR "\033[1;31m"
#define VTGG "\033[1;32m"
#define VTYY "\033[1;33m"
#define VTBB "\033[1;34m"
#define VTMM "\033[1;35m"
#define VTCC "\033[1;36m"

///////////////////////////////////////////////////////////////
// assertion

#define assert(expr) \
	do { \
		if (! (expr)) { \
printf (VTRR "ASSERT" VTO ": " #expr " [%s]" "\n", __func__); \
			exit (-1); \
		} \
	} while (0);

#define unexpected  assert
#define caller_bug  assert
#define   flow_bug  assert
#define   data_bug  assert
#define input_error assert

///////////////////////////////////////////////////////////////
// endian portability

static void store_le40 (void *dst, u40 val)
{
#if __BYTE_ORDER == __LITTLE_ENDIAN
#else
	val =         0xff   & val >> 24
	    |       0xff00   & val >> 8
	    |     0xff0000   & val << 8
	    |   0xff000000U  & val << 24
	    | 0xff00000000UL & val;
#endif
	*(u32 *)dst = (u32)val;
	*((u8 *)dst +4) = (u8)(val >> 32);
}

//static u40 load_le40 (const void *src)
//{
//u40 val
//	= *(const u32 *)src
//	| (u40)*((const u8 *)src +4) << 32;
//#if __BYTE_ORDER == __LITTLE_ENDIAN
//#else
//	val =         0xff   & val >> 24
//	    |       0xff00   & val >> 8
//	    |     0xff0000   & val << 8
//	    |   0xff000000U  & val << 24
//	    | 0xff00000000UL & val;
//#endif
//	return val;
//}

static void store_le24 (void *dst, u24 val)
{
#if __BYTE_ORDER == __LITTLE_ENDIAN
#else
	val =         0xff   & val >> 8
	    |       0xff00   & val << 8
	    |     0xff0000   & val;
#endif
	*(u16 *)dst = (u16)val;
	*((u8 *)dst +2) = (u8)(val >> 16);
}

//static u24 load_le24 (const void *src)
//{
//u24 val
//	= *(const u16 *)src
//	| (u24)*((const u8 *)src +2) << 16;
//#if __BYTE_ORDER == __LITTLE_ENDIAN
//#else
//	val =         0xff   & val >> 8
//	    |       0xff00   & val << 8
//	    |     0xff0000   & val;
//#endif
//	return val;
//}

///////////////////////////////////////////////////////////////
// singlton memory

typedef struct {
	u8 b6to0     :7;
	u8 underline :1;
} b6to0_and_underline;

typedef union {
	struct {
		u8 len_b6to0   :7;
		u8 has_header2 :1;
	};
	u8 packed;
} header1;

typedef union {
	struct {
		u8 len_b9to7            :3;
		u8 has_showmask         :1;
		u8 has_b20to7           :1;
		u8 has_fgcl3_or_bold    :1;
		u8 has_bgcl3_or_reverse :1;
		u8 has_header3          :1;
	};
	u8 packed;
} header2;

typedef union {
	struct {
		u8 has_fgcl3to24 :1;
		u8 has_bgcl3to24 :1;
		u8 reserved      :6;
	};
	u8 packed;
} header3;

typedef struct {
	u8 *heap;
	u40 heap_used;
	u24 y_end;
	struct {
		unsigned addr;
		u24 y;
	} last_seeked;
} text_backlog_s;

static text_backlog_s s_singlton = {0};

///////////////////////////////////////////////////////////////
// local

typedef struct {
	u10 cols;
	union {
		u2 header_len;
		u2 footer_len;
	};
	u14 body_len; // NOTE: (*1)
	struct {
		u14 b6to0_and_underline;
		u14 b20to7;
		u14 showmask;
		u14 fgcl3_or_bold;
		u14 bgcl3_or_reverse;
		u14 fgcl3to24;
		u14 bgcl3to24;
	} offset;
} METRICS;

static void _calc_metrics (u8 h1_packed, u8 h2_packed, u8 h3_packed,
                           METRICS *dst)
{
caller_bug(dst)
	memset (dst, 0, sizeof(METRICS));

header1 h1 = { .packed = h1_packed };
header2 h2 = { .packed = h2_packed };
header3 h3 = { .packed = h3_packed };
u10 cols
	= h1.len_b6to0
	| (h1.has_header2 ? h2.len_b9to7 : 0) << 7;

	dst->cols = cols;
	dst->header_len = 1;
	dst->body_len = cols;
	if (h2.has_b20to7) {
		dst->offset.b20to7 = dst->body_len;
		dst->body_len += cols * 2;
	}

	do {
		if (!h1.has_header2)
			break;
		++dst->header_len;
		if (h2.has_showmask) {
			dst->offset.showmask = dst->body_len;
#define BPP1_C_IS_FAKE
#ifdef BPP1_C_IS_FAKE
			dst->body_len += cols;
#else
			dst->body_len += ALIGN(8, cols) / 8;
#endif
		}
		if (h2.has_fgcl3_or_bold) {
			dst->offset.fgcl3_or_bold = dst->body_len;
			dst->body_len += (cols +1) / 2;
		}
		if (h2.has_bgcl3_or_reverse) {
			dst->offset.bgcl3_or_reverse = dst->body_len;
			dst->body_len += (cols +1) / 2;
		}

		if (!h2.has_header3)
			break;
		++dst->header_len;
		if (h3.has_fgcl3to24) {
			dst->offset.fgcl3to24 = dst->body_len;
			dst->body_len += cols * 3;
		}
		if (h3.has_bgcl3to24) {
			dst->offset.bgcl3to24 = dst->body_len;
			dst->body_len += cols * 3;
		}
	} while (0);
}

/* @retval <= m_->heap_used: success,
            > m_->heap_used: error */
static u40 _seek_forward (u40 addr, u24 y,
                          u24 plus_goal, METRICS *dst)
{
text_backlog_s *m_ = (text_backlog_s *)&s_singlton;

caller_bug(addr < m_->heap_used)
caller_bug(y +plus_goal < m_->y_end)
u24 y_goal
	= y +plus_goal;
const u40 SEEK_FAILED
	= m_->heap_used +1;

METRICS h1h2h3; header1 h1; header2 h2; header3 h3;
const u8 *p
	= &m_->heap[addr];

	h1h2h3.header_len = 0;
	while (1) {
		// scan header for metrics
data_bug(p +2 <= m_->heap +m_->heap_used) // NOTE: (*2)
		h1.packed = p[0];
		h2.packed = !(h1.has_header2) ? 0 : p[1];
data_bug(!(h2.has_header3) ||
         p +6 <= m_->heap +m_->heap_used) // NOTE: (*3)
		h3.packed = !(h2.has_header3) ? 0 : p[2];
		_calc_metrics (h1.packed, h2.packed, h3.packed, &h1h2h3);

		if (! (y < y_goal))
			break;

		// move to next
		p += h1h2h3.header_len;
		p += h1h2h3.body_len;
		p += h1h2h3.footer_len;
data_bug(p <= m_->heap +m_->heap_used)
		++y;
	}

u1 calc_metrics_failed
	= !(0 < h1h2h3.header_len) ? TRUE : FALSE;
	if (calc_metrics_failed)
		return SEEK_FAILED;

u40 found_addr
	= (u40)(p -m_->heap);
	if (dst)
		*dst = h1h2h3;
	return found_addr;
}

/* @retval <= m_->heap_used: success,
            > m_->heap_used: error */
static u40 _seek_backward (u40 addr, u24 y,
                           u24 minus_goal, METRICS *dst)
{
text_backlog_s *m_ = (text_backlog_s *)&s_singlton;

caller_bug(addr <= m_->heap_used)
caller_bug(y <= m_->y_end)
caller_bug(minus_goal <= y)
u24 y_goal
	= y -minus_goal;
const u40 SEEK_FAILED
	= m_->heap_used +1;

METRICS h1h2h3; header1 h1; header2 h2; header3 h3;
const u8 *p
	= &m_->heap[addr];

caller_bug(0 < minus_goal) // == (y_goal < y)
	h1h2h3.header_len = 0;
	for (; y_goal < y; --y) {
		// scan footer (= header) for metrics
data_bug(m_->heap +2 <= p) // NOTE: (*2)
		h1.packed = p[-1];
		h2.packed = !(h1.has_header2) ? 0 : p[-2];
data_bug(!(h2.has_header3) ||
         m_->heap +6 <= p) // NOTE: (*3)
		h3.packed = !(h2.has_header3) ? 0 : p[-3];
		_calc_metrics (h1.packed, h2.packed, h3.packed, &h1h2h3);

		// move to top of header (= end of footer on previous one)
		p -= h1h2h3.footer_len;
		p -= h1h2h3.body_len;
		p -= h1h2h3.header_len;
data_bug(m_->heap <= p)
	}

u1 calc_metrics_failed
	= !(0 < h1h2h3.header_len) ? TRUE : FALSE;
	if (calc_metrics_failed)
		return SEEK_FAILED;

u40 found_addr
	= (u40)(p -m_->heap);
	if (dst)
		*dst = h1h2h3;
	return found_addr;
}

/* @retval <= m_->heap_used: success,
            > m_->heap_used: error */
static u40 _seek (u24 y_goal, METRICS *dst)
{
text_backlog_s *m_ = (text_backlog_s *)&s_singlton;

flow_bug(y_goal < m_->y_end)
const u40 SEEK_FAILED
	= m_->heap_used +1;

u40 found_addr;
	if (! (y_goal < m_->y_end))
		found_addr = SEEK_FAILED;
	else if (y_goal < m_->last_seeked.y) {
		if (y_goal < m_->last_seeked.y -y_goal)
			found_addr = _seek_forward (0, 0, y_goal, dst);
		else
			found_addr = _seek_backward (m_->last_seeked.addr,
			                             m_->last_seeked.y,
			                             m_->last_seeked.y -y_goal,
			                             dst);
	}
	else {
		if (y_goal -m_->last_seeked.y < m_->y_end -y_goal)
			found_addr = _seek_forward (m_->last_seeked.addr,
			                            m_->last_seeked.y,
			                            y_goal -m_->last_seeked.y,
			                            dst);
		else
			found_addr = _seek_backward (m_->heap_used,
			                             m_->y_end,
			                             m_->y_end -y_goal,
			                             dst);
	}

	// memorize for next seeking
u1 seek_err
	= !(found_addr <= m_->heap_used) ? TRUE : FALSE;
	if (!seek_err) {
		m_->last_seeked.addr = found_addr;
		m_->last_seeked.y    = y_goal;
	}

	return found_addr;
}

///////////////////////////////////////////////////////////////
// public

// NOTE: temporary, same as qterminal-1.4.0
const u24 _rgb3to24[2][8] = { {
	0x000000, 0xb21818, 0x18b218, 0xb26818,
	0x1818b2, 0xb218b2, 0x18b2b2, 0xb2b2b2,
}, {
	0x000000, 0xff5454, 0x54ff54, 0xffff54,
	0x5454ff, 0xff54ff, 0x54ffff, 0xffffff,
} };

static void _add (u10 max_cols,
                  const void *showmask_,
                  const u8 *b7to0,
                  const u16 *b20to8,
                  const u8 *sgr1_packed,
                  const u8 *sgr2_packed,
                  const u21 *fgcl3to24,
                  const u21 *bgcl3to24)
{
text_backlog_s *m_ = (text_backlog_s *)&s_singlton;

const u8 *showmask
	= (const u8 *)showmask_;
const SGR1 *sgr1
	= (const SGR1 *)sgr1_packed;
const SGR2 *sgr2
	= (const SGR2 *)sgr2_packed;

u10 last_one
	= bpp1le_rfind (showmask, max_cols, 1);
u1 nothing_text_resulted_by_rfind
	= !(last_one < max_cols) ? TRUE : FALSE;
u10 x, cols
	= (nothing_text_resulted_by_rfind) ? 0
	: last_one +1;

	// convert caller input to header(footer) and body
header1 h1 = {0}; header2 h2 = {0}; header3 h3 = {0};
unexpected(cols <= 0x3ff)
	cols = min(cols, 0x3ff); // PENDING: (*4)
	h1.len_b6to0 = 0x7f & cols;

u10 first_zero
	= bpp1le_find (showmask, cols, 0);
u1 blank_not_0x20spc_included
	= (first_zero < cols) ? TRUE : FALSE;
	if (0x7f < cols)
		h2.len_b9to7 = 3 & cols >> 7;

	for (x = 0; x < cols; ++x)
		if (b20to8[x] || 0x80 & b7to0[x]) {
			h2.has_b20to7 = TRUE;
			break;
		}

	if (blank_not_0x20spc_included)
		h2.has_showmask = TRUE;

	for (x = 0; x < cols; ++x) {
u1 csi0m_or_37m
		= (7 == sgr1[x].fgcl3
		&& FALSE == sgr1[x].bold
		&& !(sgr1[x].sgr2_used && sgr2[x].fgcl_outofVGA)
		  ) ? TRUE : FALSE;
		if (!csi0m_or_37m && 1 == bpp1le_get (showmask, x)) {
			h2.has_fgcl3_or_bold = TRUE;
			break;
		}
	}

	for (x = 0; x < cols; ++x) {
u1 csi0m_or_40m
		= (0 == sgr1[x].bgcl3
	//	&& !(sgr1[x].sgr2_used && sgr2[x].reverse)
		&& !(sgr1[x].sgr2_used && sgr2[x].bgcl_outofVGA)
		 ) ? TRUE : FALSE;
		if (!csi0m_or_40m && 1 == bpp1le_get (showmask, x)) {
			h2.has_bgcl3_or_reverse = TRUE;
			break;
		}
	}

	for (x = 0; x < cols; ++x)
		if (sgr1[x].sgr2_used && sgr2[x].fgcl_outofVGA
		 && 1 == bpp1le_get (showmask, x)) {
			h3.has_fgcl3to24 = TRUE;
			break;
		}

	for (x = 0; x < cols; ++x)
		if (sgr1[x].sgr2_used && sgr2[x].bgcl_outofVGA
		 && 1 == bpp1le_get (showmask, x)) {
			h3.has_bgcl3to24 = TRUE;
			break;
		}

	h2.has_header3 = /*(h3.has_fgcl3to24
	               || h3.has_bgcl3to24)*/ (h3.packed) ? TRUE : FALSE;

	h1.has_header2 = /*(h2.len_b9to7
	               || h2.has_b20to7
	               || h2.has_showmask
	               || h2.has_fgcl3_or_bold
	               || h2.has_bgcl3_or_reverse
	               || h2.has_header3)*/ (h2.packed) ? TRUE : FALSE;

	// calculating length of header(footer) and body
METRICS h1h2h3;
	_calc_metrics (h1.packed, h2.packed, h3.packed, &h1h2h3);
unsigned adding
	= h1h2h3.header_len
	+ h1h2h3.body_len
	+ h1h2h3.footer_len;

	// .heap[] ensuring memory
u40 allocated
	= pow2_ge64(m_->heap_used);
	if (allocated < m_->heap_used +adding) {
u40 n
		= pow2_ge64(m_->heap_used +adding);
flow_bug(0 < m_->heap_used && m_->heap
     ||  0 == m_->heap_used && NULL == m_->heap)
		if (m_->heap)
			textlog_usage->remove (m_->heap);
		if (0 == m_->heap_used && NULL == m_->heap)
			m_->heap = (u8 *)malloc (n);
		else
			m_->heap = (u8 *)realloc (m_->heap, n);
		textlog_usage->add (m_->heap, n);
	}
	// .heap[]: header1/2/3
u8 *p
	= &m_->heap[m_->heap_used];
	*p++ = h1.packed;
	if (h1.has_header2)
		*p++ = h2.packed;
	if (h2.has_header3)
		*p++ = h3.packed;
	// .heap[]: line b6to0/underline, b20to7
	if (0 < cols) {
		for (x = 0; x < cols; ++x)
			*p++ = 0x7f & b7to0[x]
			     | 0x80 & sgr2[x].underline << 7;
		if (h2.has_b20to7)
			for (x = 0; x < cols; ++x) {
				*(u16 *)p = 0x0001 & b7to0[x] >> 7
				          | 0x7ffe & b20to8[x] << 1;
				p += 2;
			}
	}
	// .heap[]: line showmask
	if (h2.has_showmask) {
#ifdef BPP1_C_IS_FAKE
		memcpy (p, showmask, cols);
		p += cols;
#else
		memcpy (p, showmask, ALIGN(8, cols) / 8);
		p += ALIGN(8, cols) / 8;
#endif
	}
	// .heap[]: line fgcl3/bold
	if (h2.has_fgcl3_or_bold /*|| h3.has_fgcl3to24*/) {
		for (x = 0; x < (-2 & cols); x += 2)
			*p++ = 0x0F & sgr1[x].packed
			     | 0xF0 & sgr1[x+1].packed << 4;
		if (x < cols)
			*p++ = 0x0F & sgr1[x].packed;
	}
	// .heap[]: line bgcl3/reverse
	if (h2.has_bgcl3_or_reverse /*|| h3.has_bgcl3to24*/) {
		for (x = 0; x < (-2 & cols); x += 2)
			*p++ = 0x07 & sgr1[x].packed >> 4
			     | 0x70 & sgr1[x+1].packed;
		if (x < cols)
			*p++ = 0x07 & sgr1[x].packed >> 4;
	}
	// .heap[]: line fgcl3to24
	if (h3.has_fgcl3to24)
		for (x = 0; x < cols; ++x) {
			*p++ = 0x7f & fgcl3to24[x] >> 14; // R.b6-b0
			*p++ = 0x7f & fgcl3to24[x] >> 7; // G.b6-b0
			*p++ = 0x7f & fgcl3to24[x]; // B.b6-b0
		}
	// .heap[]: line bgcl3to24
	if (h3.has_bgcl3to24)
		for (x = 0; x < cols; ++x) {
			*p++ = 0x7f & bgcl3to24[x] >> 14; // R.b6-b0
			*p++ = 0x7f & bgcl3to24[x] >> 7; // G.b6-b0
			*p++ = 0x7f & bgcl3to24[x]; // B.b6-b0
		}
	// .heap[]: footer (for back-seek)
	if (h2.has_header3)
		*p++ = h3.packed;
	if (h1.has_header2)
		*p++ = h2.packed;
	*p++ = h1.packed;
	// epilogue
flow_bug(m_->heap_used +adding == p -m_->heap)
	m_->heap_used += adding;
	++m_->y_end;
}

static bool _get (u24 y, u10 x, u10 cols,
#ifdef BPP1_C_IS_FAKE
                  u1 *showmask_,
#else
                  u8 *showmask_,
#endif
                  u21 *unicode,
                  u24 *fgcl24, u24 *bgcl24, SGR *sgr)
{
text_backlog_s *m_ = (text_backlog_s *)&s_singlton;

caller_bug(0 < cols)
caller_bug(y < m_->y_end)
	if (! (0 < cols && y < m_->y_end))
		return false;

	// data seeking
METRICS h1h2h3; u40 found_addr
	= _seek (y, &h1h2h3);
u1 seek_err
	= !(found_addr <= m_->heap_used) ? TRUE : FALSE;
caller_bug(!seek_err)
	if (seek_err)
		return false;

const u8 *p
	= &m_->heap[found_addr];
	p += h1h2h3.header_len;

	// unpacking
u10 x_begin = x, x_end = min(x_begin +cols, h1h2h3.cols);

caller_bug(unicode)
caller_bug(sgr)
const b6to0_and_underline *u
	= (const b6to0_and_underline *)(p +h1h2h3.offset.b6to0_and_underline);
const u14 *b20to7
	=            !(0 < h1h2h3.offset.b20to7) ? NULL
	: (const u14 *)(p +h1h2h3.offset.b20to7);
	for (x = x_begin; x < x_end; ++x) {
		unicode[x -x_begin] = u[x].b6to0;
		if (b20to7)
			unicode[x -x_begin] |= b20to7[x] << 7;
		sgr[x -x_begin].underline = u[x].underline;
	}

caller_bug(showmask_)
const u1 *showmask
	=           !(0 < h1h2h3.offset.showmask) ? NULL
	: (const u1 *)(p +h1h2h3.offset.showmask);
#ifdef BPP1_C_IS_FAKE
	if (! (x_begin < x_end))
		; // nothing text area
	else if (showmask)
		memcpy (showmask_, &showmask[x_begin], x_end -x_begin);
	else
		memset (showmask_, 1, x_end -x_begin);

	if (x_end < x_begin +cols)
		memset (showmask_ +x_end, 0, x_begin +cols -x_end);
#else
const u8 *showmask = NULL;
	if (! (x_begin < x_end))
		; // nothing text area
	else if (showmask) {
		memset (showmask_, 0xff, (x_end -x_begin) / 8);
		// TODO:
	}
	else {
		// TODO:
	}

	// TODO:
#endif

caller_bug(fgcl24)
caller_bug(bgcl24)
caller_bug(sgr)
const u8 *fgcl3_or_bold
	= !(0 < h1h2h3.offset.fgcl3_or_bold) ? NULL
	:    p +h1h2h3.offset.fgcl3_or_bold;
const u8 *bgcl3_or_reverse
	= !(0 < h1h2h3.offset.bgcl3_or_reverse) ? NULL
	:    p +h1h2h3.offset.bgcl3_or_reverse;
const u8 *fgcl3to24
	= !(0 < h1h2h3.offset.fgcl3to24) ? NULL
	:    p +h1h2h3.offset.fgcl3to24;
const u8 *bgcl3to24
	= !(0 < h1h2h3.offset.bgcl3to24) ? NULL
	:    p +h1h2h3.offset.bgcl3to24;

	for (x = x_begin; x < x_end; ++x) {
		if (showmask && 0 == bpp1le_get (showmask, x)) {
#if 0
			fgcl24[x -x_begin] = 0;
			sgr[x -x_begin].packed = 0;
#endif // never needed if caller uses 'showmask' correctly
			continue;
		}

		do {
			if (NULL == fgcl3_or_bold) {
				sgr[x -x_begin].bold = FALSE;
				fgcl24[x -x_begin] = _rgb3to24[0][7]; // '\033[37|0m'
				break;
			}
SGR1 sgr1
			= { .packed = 0x0f & fgcl3_or_bold[x / 2] >> (1 & x ? 4 : 0) };
			sgr[x -x_begin].bold = sgr1.bold;

			if (NULL == fgcl3to24) {
				fgcl24[x -x_begin] = _rgb3to24[sgr1.bold][sgr1.fgcl3];
				break;
			}
const u8 *p
			= fgcl3to24 +(x -x_begin) * 3;
u24 cl24
			= 0x800000 & sgr1.fgcl3 << (23 -0) // R.b7
			| 0x7f0000 & p[0] << 16 // R.b6-b0
			| 0x008000 & sgr1.fgcl3 << (15 -1) // G.b7
			| 0x007f00 & p[1] << 8 // G.b6-b0
			| 0x000080 & sgr1.fgcl3 << ( 7 -2) // B.b7
			| 0x00007f & p[2]; // B.b6-b0
			fgcl24[x -x_begin] = cl24;
		} while (0);

		do {
			if (NULL == bgcl3_or_reverse) {
				bgcl24[x -x_begin] = _rgb3to24[0][0]; // '\033[40|0m'
			//	sgr[x -x_begin].reverse = FALSE;
				break;
			}
SGR1 sgr1
			= { .packed = 0x70 & bgcl3_or_reverse[x / 2] << (1 & x ? 0 : 4) };
		//	sgr[x -x_begin].reverse = sgr1.reverse;
			if (NULL == bgcl3to24) {
				bgcl24[x -x_begin] = _rgb3to24[0][sgr1.bgcl3];
				break;
			}
const u8 *p
			= bgcl3to24 +(x -x_begin) * 3;
u24 cl24
			= 0x800000 & sgr1.bgcl3 << (23 -0) // R.b7
			| 0x7f0000 & p[0] << 16 // R.b6-b0
			| 0x008000 & sgr1.bgcl3 << (15 -1) // G.b7
			| 0x007f00 & p[1] << 8 // G.b6-b0
			| 0x000080 & sgr1.bgcl3 << ( 7 -2) // B.b7
			| 0x00007f & p[2]; // B.b6-b0
			bgcl24[x -x_begin] = cl24;
		} while (0);
	}
#if 0
	for (; x < x_begin +cols; ++x) {
		fgcl24[x -x_begin] = 0;
		bgcl24[x -x_begin] = 0;
		sgr[x -x_begin].packed = 0;
	}
#endif // never needed if caller uses 'showmask' correctly

	return true;
}

static bool _save (int fd, u40 *total_written)
{
text_backlog_s *m_ = (text_backlog_s *)&s_singlton;

unsigned header_sent = 0; u40 sent = 0;
u8 header[8];
	do {
		// header
		store_le40 (header +0, m_->heap_used);
		store_le24 (header +5, m_->y_end);
ssize_t written
		= write (fd, header, usizeof(header));
		if (! (usizeof(header) == written))
			break;
		header_sent += written;

		// body
		if (! (m_->heap && 0 < m_->heap_used))
			break;
		do {
ssize_t written
			= write (fd, m_->heap +sent, m_->heap_used -sent);
			if (0 <= written)
				sent += written;
			else if (! (-1 == written && EAGAIN == errno))
				break;
		} while (sent < m_->heap_used);
	} while (0);

	if (total_written)
		*total_written = header_sent +sent;

u1 aborted
	= (header_sent < usizeof(header) ||
	   m_->heap && sent < m_->heap_used) ? TRUE : FALSE;
	if (aborted) {
printf ("unexpected error: !write() @err=%d" "\n",
        errno); // TODO: (*5)
		return false;
	}
	return true;
}

///////////////////////////////////////////////////////////////
// readability sugar

static const READABILITY_SUGAR_TEXT_BACKLOG _text_backlog = {
	.add = _add,
	.get = _get,
	.save = _save,
};
const READABILITY_SUGAR_TEXT_BACKLOG *text_backlog = &_text_backlog;

///////////////////////////////////////////////////////////////
// footnote

/* NOTE: (*1)
   max: u10(b7to0/underline)
      + u10/8(showmask)
      + u10*2(text_b20to8)
      + u10/2(fgcl3_or_bold)
      + u10/2(bgcl3_or_reverse)
      + u10*3(fgcl3to24)
      + u10*3(bgcl3to24)
      = u10*10.125 > u13 < u14

   NOTE: (*2)
   2 bytes available because even zero length line
   has header1 and footer1 at least.

   NOTE: (*3)
   6 bytes available because existance of header3 or footer3
   means existance of header1/2/3 and footer1/2/3 at least.

   PENDING: (*4)
   1024 over letters (= 8x16 font on 8192xH over display) is
   unexpected.

	TODO: (*5)
	User should be given error message through status bar.
 */
