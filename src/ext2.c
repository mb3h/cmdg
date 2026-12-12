/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/ext2.c
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
//#include <features.h>
#include <endian.h>
#include <stdint.h>

#include "ext2.h"
#include "helper/pow2_ge.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h> // exit
#include <memory.h>
#include <malloc.h>
#include <alloca.h>
#include <errno.h> // EAGAIN
#include <fcntl.h> // open creat
#ifndef S_IFREG
//# define S_IFLNK 0xA000
# define S_IFREG 0x8000
# define S_IFDIR 0x4000
#endif
#define S_IFMASK 0xf000
#include <unistd.h> // close read write lseek

typedef uint32_t u32, u22;
typedef  uint8_t u8, u1, u3, u5, u6;
typedef uint16_t u16;
typedef uint64_t u64, u40;

#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define usizeof(x) (unsigned)sizeof(x) // part of 64bit supports.
#define uoffsetof(x,a) (unsigned)offsetof(x,a) // part of 64bit supports.
#define   ALIGN(a,x) ((x)+(a)-1 - ((x)+(a)-1)%(a))
#define PADDING(a,x) (    (a)-1 - ((x)+(a)-1)%(a))

#define FALSE 0
#define TRUE  1
///////////////////////////////////////////////////////////////
// configuration

//#define RESERVED_FOR_RESCUE 600
#define RESERVED_FOR_RESCUE 0

//#define INODE_SIZE 256
#define INODE_SIZE 128

#define AUTHORING_UID        1000
#define AUTHORING_GID        1000
#define AUTHORING_PERMISSION 0644

//#define AUTHORING_BLOCK_SIZE 4096 // 4KB  NOTE: (*1)
#define AUTHORING_BLOCK_SIZE 1024 // 1KB  NOTE: (*1)

///////////////////////////////////////////////////////////////
// specification
// cf) https://www.nongnu.org/ext2-doc/ext2.html
// cf) "mke2fs" command behavior

#define EXT2_SUPER_MAGIC                    0xef53 // +038,2
#define EXT2_ERRORS_CONTINUE                1      // +03c,2
#define EXT2_DYNAMIC_REV                    1      // +04c,4
#define EXT2_FEATURE_COMPAT_EXT_ATTR        0x0008 // +05c,4
#define EXT2_FEATURE_COMPAT_DIR_INDEX       0x0020 // +05c,4
#define EXT2_FEATURE_INCOMPAT_FILETYPE      0x0002 // +060,4
#define EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER 0x0001 // +064,4

#define INNER_I_BLOCKS 12
#define SINGLE_II      12
#define DOUBLE_II      13
#define TRIPLE_II      14
#define  I_BLOCK_COUNT 15

#define  ROOT_INO 2
#define FIRST_INO 11

#define FT_FILE 1
#define FT_DIR  2
#define FT_LINK 7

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

#define caller_bug  assert
#define   flow_bug  assert
#define   spec_bug  assert
#define unexpected  assert
#define unimpl_yet  assert

///////////////////////////////////////////////////////////////
// helper

/* @retval == count: success
            < count: abort on the road (unexpected error) */
static size_t read2 (int fd, void *buf_, size_t count)
{
u8 *buf = (u8 *)buf_;

size_t total_got = 0;
	while (total_got < count) {
ssize_t got
		= read (fd, buf +total_got, count -total_got);
		if (0 < got)
			total_got += (size_t)got;
		else if (! (-1 == got && EAGAIN == errno))
			break; // unexpected error
	}
	return total_got;
}

/* @retval == count: success
            < count: abort on the road (unexpected error) */
static size_t write2 (int fd, const void *buf_, size_t count)
{
const u8 *buf = (const u8 *)buf_;

size_t total_written = 0;
	while (total_written < count) {
ssize_t written
		= write (fd, buf +total_written, count -total_written);
		if (0 < written)
			total_written += (size_t)written;
		else if (! (-1 == written && EAGAIN == errno))
			break; // unexpected error
	}
	return total_written;
}

static u5 log2_ (u32 n)
{
	if (0 == n) return 0;
u5 i;
	for (i = 0; i < 31; ++i)
		if (1 & n >> i)
			break;
caller_bug(1 == n >> i)
	return i;
}

static void _bpp1le_fill (void *bpp1_,
                          unsigned offset, unsigned count)
{
u32 *bpp1 = (u32 *)bpp1_; // NOTE: (*2)
	if (0 == count) return;

u32 first_shape
	= 0xffffffffU << offset % 32;
u32 last_shape
	= 0xffffffffU >> 31 - (offset +count +31) % 32;
#if __BYTE_ORDER == __LITTLE_ENDIAN
#else
	first_shape =       0xff  & first_shape >> 24
	            |     0xff00  & first_shape >> 8
	            |   0xff0000  & first_shape << 8
	            | 0xff000000U & first_shape << 24;
	last_shape =       0xff  & last_shape >> 24
	           |     0xff00  & last_shape >> 8
	           |   0xff0000  & last_shape << 8
	           | 0xff000000U & last_shape << 24;
#endif

unsigned begin
	= offset / 32;
unsigned end
	= (offset +count +31) / 32; // round up
	if (begin +1 == end) {
		bpp1[begin] |= first_shape & last_shape;
		return;
	}
	if (! (0xffffffffU == first_shape))
		bpp1[begin++] |= first_shape;
	if (! (0xffffffffU == last_shape))
		bpp1[--end] |= last_shape;
	if (begin < end)
		memset (bpp1 +begin, 0xff, (end -begin) * usizeof(bpp1[0]));
}

/* ATTENTION: This is mirror from "bpp1.c".
              This is placed until its fake coding will be solved.
   @retval 0:found at [+0,b0]
           1:found at [+0,b1]
           ...
           n-1:found at [+(n-1)/8,b<(n-1)%8>]
           n: not found
   @remark N*8+0..+7 = bits_[N].LSB..MSB(b0..b7) (not MSB..LSB) */
unsigned _bpp1le_find (const void *bpp1_,
                       unsigned offset, unsigned count, u1 b)
{
const u32 *bpp1 = (const u32 *)bpp1_;
	if (0 == count) return offset +count; // not found

u32 first_shape
	= 0xffffffffU << offset % 32;
u32 last_shape
	= 0xffffffffU >> 31 - (offset +count +31) % 32;
#if __BYTE_ORDER == __LITTLE_ENDIAN
#else
	first_shape =       0xff  & first_shape >> 24
	            |     0xff00  & first_shape >> 8
	            |   0xff0000  & first_shape << 8
	            | 0xff000000U & first_shape << 24;
	last_shape =       0xff  & last_shape >> 24
	           |     0xff00  & last_shape >> 8
	           |   0xff0000  & last_shape << 8
	           | 0xff000000U & last_shape << 24;
#endif

unsigned begin
	= offset / 32;
unsigned end
	= (offset +count +31) / 32; // round up

unsigned i = begin; u32 dw = 0;
	do {
		// single word
		if (i +1 == end) {
			dw = (0 == b) ? ~bpp1[i] : bpp1[i];
			dw &= first_shape & last_shape;
			if (dw)
				break;
			return offset +count; // not found
		}

		// first word
		if (! (0xffffffffU == first_shape)) {
			dw = (0 == b) ? ~bpp1[i] : bpp1[i];
			dw &= first_shape;
			if (dw)
				break; // found
			++i;
		}

		// main words
		if (! (0xffffffffU == last_shape))
			--end;
		for (; i < end; ++i) {
			dw = (0 == b) ? ~bpp1[i] : bpp1[i];
			if (dw)
				break;
		}
		if (i < end)
			break; // found

		// last word
		if (! (0xffffffffU == last_shape)) {
			dw = (0 == b) ? ~bpp1[i] : bpp1[i];
			dw &= last_shape;
			if (dw)
				break; // found
		}
		return offset +count; // not found
	} while (0);

	// found
u6 bitpos;
	for (bitpos = 0; bitpos < 32; ++bitpos)
#if __BYTE_ORDER == __LITTLE_ENDIAN
		if (1 & dw >> bitpos)
			break;
#else
# error "big endian code not enough."
#endif
flow_bug(bitpos < 32)

	return i * 32 +bitpos;
}

static void _ii_block_calc_split (u16 bs, u32 file_len,
                                  u32 *n_, u32 *s_,
                                  u32 *d_, u32 *t_)
{
caller_bug(1024 <= bs)

u32 law // how many index table does 1-block contain?
	= bs / usizeof(u32);

u32 d_block_count
	= ALIGN(bs, file_len) / bs;

u32 n = 0, s = 0, d = 0, t = 0;
	do {
		n = d_block_count;

		if (! (INNER_I_BLOCKS < n)) // i_block[12] needed?
			break;
		s = n -INNER_I_BLOCKS, n -= INNER_I_BLOCKS;

		if (! (law < s)) // [13] needed?
			break;
		d = s -law, s = law;

		if (! (law * law < d)) // [14] needed?
			break;
		t = d -law * law, d = law * law;

unexpected(t <= law * law * law) // PENDING: (*3)
	} while (0);

	if (n_)
		*n_ = n;
	if (s_)
		*s_ = s;
	if (d_)
		*d_ = d;
	if (t_)
		*t_ = t;
}

static u32 _ii_block_calc_needed (u16 bs,
                                  u32 n, u32 s, u32 d, u32 t)
{
caller_bug(1024 <= bs)

u32 law // how many index table does 1-block contain?
	= bs / usizeof(u32);

u32 ii_block_count = 0;
	if (0 < s) // branch of [12]
		ii_block_count += 1;
	if (0 < d) // [13]
		ii_block_count += 1 +ALIGN(law, d) / law;
	if (0 < t) // [14]
		ii_block_count += 1 +law +ALIGN(law * law, t) / (law * law);

	return ii_block_count;
}

// 0, 1 and powers of 3, 5 and 7
static unsigned _super_block_get_next_group (unsigned prev)
{
	if (0 == prev)
		return 1;

unsigned v3, v5, v7;
	v3 = v5 = v7 = 1;
	while (! (prev < v3))
		v3 *= 3;
	while (! (prev < v5))
		v5 *= 5;
	while (! (prev < v7))
		v7 *= 7;

	if (v3 < v7 && v3 < v5)
		return v3;
	else if (v5 < v7 && v5 < v3)
		return v5;
	else /*if (v7 < v3 && v7 < v5)*/
		return v7;
}

///////////////////////////////////////////////////////////////
// data structure
// cf) https://www.nongnu.org/ext2-doc/ext2.html

typedef struct {
	u16 i_mode                ; // +000,4
	u16 i_uid                 ; // +002,4
	u32 i_size                ; // +004,4
	u32 i_atime               ; // +008,4
	u32 i_ctime               ; // +00c,4
	u32 i_mtime               ; // +010,4
	u32 i_dtime               ; // +014,4
	u16 i_gid                 ; // +018,4
	u16 i_links_count         ; // +01a,4
	u32 i_blocks              ; // +01c,4
	u8  zero_32[8];
	u32 i_block[I_BLOCK_COUNT]; // +028,60
	u32 i_generation          ; // +064,4
	u8  zero_104[24];
} INODE;

typedef struct {
	u32 s_inodes_count      ; // +000,4
	u32 s_blocks_count      ; // +004,4
	u32 s_r_blocks_count    ; // +008,4
	u32 s_free_blocks_count ; // +00c,4
	u32 s_free_inodes_count ; // +010,4
	u32 s_first_data_block  ; // +014,4
	u32 s_log_block_size    ; // +018,4
	u32 s_log_frag_size     ; // +01c,4
	u32 s_blocks_per_group  ; // +020,4
	u32 s_frags_per_group   ; // +024,4
	u32 s_inodes_per_group  ; // +028,4
	u32 s_mtime             ; // +02c,4
	u32 s_wtime             ; // +030,4
	u8  zero_52[2];
	u16 s_max_mnt_count     ; // +036,2
	u16 s_magic             ; // +038,2
	u8  zero_58[2];
	u16 s_errors            ; // +03c,2
	u8  zero_62[2];
	u32 s_lastcheck         ; // +040,4
	u8  zero_68[8];
	u32 s_rev_level         ; // +04c,4
	u8  zero_80[4];
	u32 s_first_ino         ; // +054,4
	u16 s_inode_size        ; // +058,2
	u16 s_block_group_nr    ; // +05a,2
	u32 s_feature_compat    ; // +05c,4
	u32 s_feature_incompat  ; // +060,4
	u32 s_feature_ro_compat ; // +064,4
	u8  s_uuid[16]          ; // +068,16
	u8  zero_120[86];
	u16 s_padding1          ; // +0ce,2
	u8  zero_208[28];
	u32 s_hash_seed[4]      ; // +0ec,16
	u8  s_def_hash_version  ; // +0fc,1
	u8  zero_253[3];
	u32 s_default_mount_opts; // +100,4
	u8  zero_260[4];
	u32 s_reserved[190]     ; // +108,760
} SUPER_BLOCK;

typedef struct {
	u32  inode    ; // +000,4
	u16  rec_len  ; // +004,2
	u8   name_len ; // +006,1
	u8   file_type; // +007,1
	char name[0]  ; // +008,align4(name_len)
} DIR_ENTRY;

typedef struct {
	u32 bg_block_bitmap     ; // +000,4
	u32 bg_inode_bitmap     ; // +004,4
	u32 bg_inode_table      ; // +008,4
	u16 bg_free_blocks_count; // +00c,2
	u16 bg_free_inodes_count; // +00e,2
	u16 bg_used_dirs_count  ; // +010,2
	u16 bg_pad              ; // +012,2
	u8  padding[12];
} GROUP;

///////////////////////////////////////////////////////////////
// singlton memory

typedef struct {
	u16 bs;
	// _create() _authoring()
	u8 *block_map;
	u8 *inode_map;
	u8 *inode_tab;
	GROUP *groups;
	u8 *rootdir;
	u32 *d_ii_block;
	struct {
		unsigned  block_map;
		unsigned  inode_map;
		unsigned  inode_tab;
		unsigned     groups;
		unsigned    rootdir;
		unsigned d_ii_block;
	} reserved;
	// _block_alloc_naked() _super_block_make()
	u32 s_blocks_per_group; // +020,4
	// _super_block_make()
	u32 s_inodes_count    ; // +000,4
	u32 s_blocks_count    ; // +004,4
	u16 s_inode_size      ; // +058,2
	// _commit()
	u32 written_block_end;
} ext2_s;

static ext2_s s_singlton = {0};

///////////////////////////////////////////////////////////////
// operation (Super Block)

static void _super_block_make (SUPER_BLOCK *sb, u32 s_wtime)
{
ext2_s *m_ = &s_singlton;

unsigned groups_count
	= ALIGN(m_->s_blocks_per_group, m_->s_blocks_count)
	      / m_->s_blocks_per_group;
u32 s_free_blocks_count = 0;
u32 s_free_inodes_count = 0;
unsigned g;
	for (g = 0; g < groups_count; ++g) {
		s_free_blocks_count += m_->groups[g].bg_free_blocks_count;
		s_free_inodes_count += m_->groups[g].bg_free_inodes_count;
	}

flow_bug(0 < m_->bs)
	memset (sb, 0, sizeof(SUPER_BLOCK));
	sb->s_inodes_count       = m_->s_inodes_count     ; // +000,4
	sb->s_blocks_count       = m_->s_blocks_count     ; // +004,4
	sb->s_r_blocks_count     = RESERVED_FOR_RESCUE    ; // +008,4
	sb->s_free_blocks_count  = s_free_blocks_count    ; // +00c,4
	sb->s_free_inodes_count  = s_free_inodes_count    ; // +010,4
	sb->s_first_data_block   = +0x400 / m_->bs        ; // +014,4
	sb->s_log_block_size     = log2_(m_->bs) -10      ; // +018,4
	sb->s_log_frag_size      = log2_(m_->bs) -10      ; // +01c,4
	sb->s_blocks_per_group   = m_->s_blocks_per_group ; // +020,4
	sb->s_frags_per_group    = m_->s_blocks_per_group ; // +024,4
	sb->s_inodes_per_group   = m_->s_inodes_count
	                         / groups_count           ; // +028,4
	sb->s_mtime              = s_wtime                ; // +02c,4
	sb->s_wtime              = s_wtime                ; // +030,4
	sb->s_max_mnt_count      = 0xffff                 ; // +036,2
	sb->s_magic              = EXT2_SUPER_MAGIC       ; // +038,2
	sb->s_errors             = EXT2_ERRORS_CONTINUE   ; // +03c,2
	sb->s_lastcheck          = s_wtime                ; // +040,4
	sb->s_rev_level          = EXT2_DYNAMIC_REV       ; // +04c,4 NOTE: (*4)
	sb->s_first_ino          = FIRST_INO              ; // +054,4
	sb->s_inode_size         = m_->s_inode_size       ; // +058,2
	sb->s_feature_compat     = EXT2_FEATURE_COMPAT_EXT_ATTR
	                         | EXT2_FEATURE_COMPAT_DIR_INDEX
	                                                  ; // +05c,4
	sb->s_feature_incompat   = EXT2_FEATURE_INCOMPAT_FILETYPE
	                                                  ; // +060,4
	sb->s_feature_ro_compat  = EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER
	                                                  ; // +064,4
u8 uuid[16]
	= { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 
	    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }; // PENDING: supposed uuid
	memcpy (sb->s_uuid, uuid, 16)                     ; // +068,16
//	sb->s_padding1           = 0x002e                 ; // +0ce,2
u32 hash_seed[4]
	= { 0x00000000, 0x00000000, 0x00000000, 0x00000000 }; // PENDING: supposed hash_seed
	memcpy (sb->s_hash_seed,
	        hash_seed, usizeof(u32) * 4)             ; // +0ec,16
	sb->s_def_hash_version   = 1                     ; // +0fc,1
	sb->s_default_mount_opts = 0x000c                ; // +100,4
unexpected(0x108 == uoffsetof(SUPER_BLOCK, s_reserved))
	sb->s_reserved[0]        = s_wtime   /*s_ctime?*/; // +108,4
}

///////////////////////////////////////////////////////////////
// operation (raw Block)

static bool _block_write (int fd, u32 block,
                          const void *s, unsigned n, u8 pad)
{
ext2_s *m_ = &s_singlton;

	lseek (fd, block * m_->bs, SEEK_SET);

	// body
unsigned written, padding_len;
	if (NULL == s || 0 == n) {
		n = max(1, n); // writes 1 block at least
		padding_len = ALIGN(m_->bs, n);
	}
	else /*if (0 < n)*/ {
		written = (unsigned)write2 (fd, s, n);
		if (written < n)
			return false;
		padding_len = PADDING(m_->bs, n);
	}

	// gap of block-size
	if (0 < padding_len) {
u8 *padding
		= (u8 *)alloca (padding_len);
		memset (padding, pad, padding_len);
		written = (unsigned)write2 (fd, padding, padding_len);
		if (written < padding_len)
			return false;
	}

	// written end memorizing
u32 written_block_end
	= block +(n +padding_len) / m_->bs;
	if (m_->written_block_end < written_block_end)
		m_->written_block_end = written_block_end;

	return true;
}

static bool _block_read (int fd, u32 block, void *s)
{
ext2_s *m_ = &s_singlton;

	lseek (fd, block * m_->bs, SEEK_SET);
unsigned got
	= (unsigned)read2 (fd, s, m_->bs);

	if (got < m_->bs)
		return false;
	return true;
}

static void _ii_block_write (int fd,
                             const u32 *ii_block,
                             u32 ii_block_count,
                             u32 i_block[I_BLOCK_COUNT],
                             u32 s, u32 d, u32 t,
                             const u32 *d_block)
{
ext2_s *m_ = &s_singlton;

u32 law // how many index table does 1-block contain?
	= m_->bs / usizeof(u32);

u32 *index_s1
	= (u32 *)alloca (m_->bs);
unsigned d_ptr = 0, i;
	if (0 < s) {
caller_bug(s <= law)
caller_bug(1 <= ii_block_count)
		i_block[SINGLE_II] = ii_block[0];
unsigned i;
		for (i = 0; i < s; ++i)
			index_s1[i] = d_block[d_ptr++];
		_block_write (fd, ii_block[0],
		              index_s1, usizeof(u32) * s, 0x00);
	}

u32 *index_d2
	= (u32 *)alloca (m_->bs);
	if (0 < d) {
caller_bug(d <= law * law)
caller_bug(1
          +1 +ALIGN(law, d) / law <= ii_block_count)
		i_block[DOUBLE_II] = ii_block[1];
unsigned i;
		for (i = 0; i < d; ++i) {
			index_d2[i % law] = d_block[d_ptr++];

			if (! (0 == (i +1) % law || i +1 == d))
				continue;
unsigned s1_ptr, d2_chunk;
			s1_ptr = i / law, d2_chunk = (i % law) +1;
			_block_write (fd, ii_block[2 +s1_ptr],
			              index_d2, usizeof(u32) * d2_chunk, 0x00);
			index_s1[s1_ptr] = ii_block[2 +s1_ptr];
		}
unsigned s1_chunk
		= ALIGN(law, d) / law;
		_block_write (fd, ii_block[1],
		              index_s1, usizeof(u32) * s1_chunk, 0x00);
	}

#if 1 // NOTE: (*5)
u32 *index_t3
	= (u32 *)alloca (m_->bs);
	if (0 < t) {
caller_bug(t <= law * law * law)
caller_bug(1
          +1 +law
          +1 +law +ALIGN(law * law, t)
                      / (law * law) <= ii_block_count)
		i_block[TRIPLE_II] = ii_block[2 +law];
unsigned i;
		for (i = 0; i < t; ++i) {
			index_t3[i % law] = d_block[d_ptr++];

			if (! (0 == (i +1) % law || i +1 == t))
				continue;
unsigned d2_ptr, t3_chunk;
			d2_ptr = i / law % law, t3_chunk = (i % law) +1;
			_block_write (fd, ii_block[2 +law +1 +law +d2_ptr],
			              index_t3, usizeof(u32) * t3_chunk, 0x00);
			index_d2[d2_ptr] = ii_block[2 +law +1 +law +d2_ptr];

			if (! (0 == (i +1) / law % law || i +1 == t))
				continue;
unsigned s1_ptr, d2_chunk;
			s1_ptr = i / (law * law), d2_chunk = (i / law % law) +1;
			_block_write (fd, ii_block[2 +law +1 +s1_ptr],
			              index_d2, usizeof(u32) * d2_chunk, 0x00);
			index_s1[s1_ptr] = ii_block[2 +law +1 +s1_ptr];
		}
unsigned s1_chunk
		= ALIGN(law * law, t) / (law * law);
		_block_write (fd, ii_block[2 +law],
		              index_s1, usizeof(u32) * s1_chunk, 0x00);
	}
#endif
}

static void _ii_block_read (int fd,
                            const u32 i_block[I_BLOCK_COUNT],
                            u32 s, u32 d, u32 t,
                            u32 *d_block)
{
ext2_s *m_ = &s_singlton;

u32 law // how many index table does 1-block contain?
	= m_->bs / usizeof(u32);

u32 *index_s1
	= (u32 *)alloca (m_->bs);
unsigned d_ptr = 0, i;
	if (0 < s) {
caller_bug(s <= law)
		_block_read (fd, i_block[SINGLE_II], index_s1);
		memcpy (d_block +d_ptr, index_s1, usizeof(u32) * s);
		d_ptr += s;
	}

u32 *index_d2
	= (u32 *)alloca (m_->bs);
	if (0 < d) {
caller_bug(d <= law * law)
		_block_read (fd, i_block[DOUBLE_II], index_s1);
unsigned i;
		for (i = 0; i < d; i += law) {
unsigned s1_ptr, d2_chunk;
			s1_ptr = i / law, d2_chunk = min(law, d -i);
			_block_read (fd, index_s1[s1_ptr], index_d2);
			memcpy (d_block +d_ptr, index_d2, usizeof(u32) * d2_chunk);
			d_ptr += d2_chunk;
		}
	}

#if 1 // NOTE: (*5)
u32 *index_t3
	= (u32 *)alloca (m_->bs);
	if (0 < t) {
caller_bug(t <= law * law * law)
		_block_read (fd, i_block[TRIPLE_II], index_s1);
unsigned i;
		for (i = 0; i < t; ++i) {
			// TODO:
		}
	}
#endif
}

///////////////////////////////////////////////////////////////
// operation (Block Bitmap)

/* @note This coding writes bitmap = 1 without making sure
         bitmap = 0, it means "conflict always ignored".
         You can't use this when you're not sure bitmap = 0. */
static void _block_alloc_naked (u32 block, u32 n)
{
ext2_s *m_ = &s_singlton;

	_bpp1le_fill (m_->block_map, block, n);
u32 end
	= block +n;
	while (block < end) {
u22 g
		= block / m_->s_blocks_per_group;
u32 period
		= min(end, (g +1) * m_->s_blocks_per_group);
		m_->groups[g].bg_free_blocks_count -= period -block;
		block = period;
	}
}

static bool _block_alloc (unsigned blocks_count, u32 *blocks)
{
ext2_s *m_ = &s_singlton;

unsigned i = 0; u32 found = 0;
	while (i < blocks_count) {
		found = _bpp1le_find (m_->block_map,
		                      found, m_->s_blocks_count -found, 0);
flow_bug(found < m_->s_blocks_count)
		if (! (found < m_->s_blocks_count))
			return false; // not enough free block
		m_->block_map[found / 8] |= 1 << found % 8;
unsigned g
		= found / m_->s_blocks_per_group;
		--m_->groups[g].bg_free_blocks_count;
		blocks[i++] = found++;
	}
	return true;
}

///////////////////////////////////////////////////////////////
// operation (Inode Bitmap)

/* @note This coding writes bitmap = 1 without making sure
         bitmap = 0, it means "conflict always ignored".
         You can't use this when you're not sure bitmap = 0. */
static void _inode_alloc_naked (u32 inode, u32 n, u3 file_type)
{
ext2_s *m_ = &s_singlton;

unsigned groups_count
	= ALIGN(m_->s_blocks_per_group, m_->s_blocks_count)
	      / m_->s_blocks_per_group;
u32 s_inodes_per_group
	= ALIGN(groups_count, m_->s_inodes_count)
	      / groups_count;
caller_bug(0 < inode)
u32 index
	= max(1, inode) -1; // NOTE: (*6)

	_bpp1le_fill (m_->inode_map, index, n);
u32 end
	= index +n;
	while (index < end) {
u22 g
		= index / s_inodes_per_group;
u32 period
		= min(end, (g +1) * s_inodes_per_group);
		m_->groups[g].bg_free_inodes_count -= period -index;
		if (FT_DIR == file_type)
			m_->groups[g].bg_used_dirs_count += period -index;
		index = period;
	}
}

///////////////////////////////////////////////////////////////
// operation (Inode Table, Data Block)

// EXT2: small(60bytes) file handles .i_block[15] as data area
static void _inode_small_write (u32 *i_block,
                                const void *data, u32 i_size,
                                u8 pad)
{
caller_bug(i_size <= usizeof(u32) * I_BLOCK_COUNT)
	memcpy (i_block, data, i_size);
unsigned padding
	= usizeof(u32) * I_BLOCK_COUNT -i_size;
	if (0 < padding)
		memset ((u8 *)i_block +i_size, pad, padding);
}

// EXT2: normal(> 60bytes) file
static void _inode_data_write (int fd, u32 *d_block,
                               const void *data_, u32 i_size,
                               u8 pad)
{
ext2_s *m_ = &s_singlton;

caller_bug(usizeof(u32) * I_BLOCK_COUNT < i_size)
const u8 *data
	= (const u8 *)data_;
u32 offset = 0; unsigned i = 0;
	for (; offset < i_size; offset += m_->bs, ++i) {
u32 chunk
		= min(i_size -offset, m_->bs);
		_block_write (fd, d_block[i], data +offset, chunk, pad);
	}              
}

static u32 _inode_create (int fd, u32 inode,
                          const INODE *src, const void *data,
                          u8 pad)
{
ext2_s *m_ = &s_singlton;

unimpl_yet(S_IFDIR == (S_IFMASK & src->i_mode)
        || S_IFREG == (S_IFMASK & src->i_mode))
u1 allocate_only
	= (NULL == data) ? TRUE : FALSE;

	// Inode Table
u1 empty_inode_finding
	= (0 == inode) ? TRUE : FALSE;
	if (empty_inode_finding) {
unsigned found
		= _bpp1le_find (m_->inode_map,
		                0, m_->s_inodes_count, 0);
flow_bug(found < m_->s_inodes_count)
		if (! (found < m_->s_inodes_count))
			return 0; // inode full
		inode = found +1; // NOTE: (*6)
	}
unsigned tab_offset
	= (inode -1) * m_->s_inode_size; // NOTE: (*6)
INODE *dst
	= (INODE *)(m_->inode_tab +tab_offset);
	memcpy (dst, src, m_->s_inode_size);
	do {
		if (src->i_size <= usizeof(dst->i_block)) {
			if (allocate_only)
				break;
			_inode_small_write (dst->i_block, data, src->i_size, pad);
			break;
		}

		// Data Block (allocate)
u32 n, s, d, t;
		_ii_block_calc_split (m_->bs, src->i_size, &n, &s, &d, &t);
u32 ii_block_count
		= _ii_block_calc_needed (m_->bs, n, s, d, t);
u32 d_block_count
		= ALIGN(m_->bs, src->i_size) / m_->bs;

unsigned cb
		= pow2_ge(usizeof(u32) * (d_block_count +ii_block_count));
		if (m_->reserved.d_ii_block < cb) {
			m_->d_ii_block = (NULL == m_->d_ii_block)
			               ? (u32 *)malloc (cb)
			               : (u32 *)realloc (m_->d_ii_block, cb);
			m_->reserved.d_ii_block = cb;
		}
bool dbg = // 26b20
		_block_alloc (d_block_count +ii_block_count, m_->d_ii_block);
flow_bug(dbg) // 26b20

		// Inode Block (i_block[])
u32 *d_block
		= m_->d_ii_block +0;
		memcpy (dst->i_block, d_block,
		        usizeof(u32) * min(d_block_count, INNER_I_BLOCKS));
		if (d_block_count < INNER_I_BLOCKS)
			memset (dst->i_block +d_block_count, 0,
			        usizeof(u32) * (INNER_I_BLOCKS -d_block_count));

unsigned law
	= m_->bs / usizeof(u32);
flow_bug(0 == s && 0 == ii_block_count
       || 0 < s && 1 == ii_block_count
       || 0 < d && 2 +ALIGN(law, d) / law == ii_block_count
       || 0 < t && 3 +law +ALIGN(law * law, t) / (law * law) == ii_block_count)
flow_bug(d_block_count < INNER_I_BLOCKS && n == d_block_count
                      || INNER_I_BLOCKS +s == d_block_count
                      || INNER_I_BLOCKS +law +d == d_block_count
                      || INNER_I_BLOCKS +law +law * law +t == d_block_count)
		// Data Block (additional i_block[])
u32 *ii_block
		= m_->d_ii_block +d_block_count;
		if (0 < s || 0 < d || 0 < t)
			_ii_block_write (fd,
			                 ii_block, ii_block_count, dst->i_block,
			                 s, d, t, d_block +INNER_I_BLOCKS);

		if (allocate_only)
			break;
		_inode_data_write (fd, d_block, data, src->i_size, pad);
	} while (0);

	// Inode Bitmap
	// Block Group Descriptor Table (.bg_free_inodes_count)
	// Block Group Descriptor Table (.bg_used_dirs_count)
	_inode_alloc_naked (inode, 1, FT_DIR);

	return inode;
}

// PENDING: conflict checking
static void _inode_modify (int fd, u32 inode,
                           const void *data, u32 i_size, u8 pad)
{
ext2_s *m_ = &s_singlton;

unimpl_yet(2 == inode)
u1 header_only
	= (NULL == data) ? TRUE : FALSE;

	// Inode Table
unsigned tab_offset
	= (inode -1) * m_->s_inode_size; // NOTE: (*6)
INODE *dst
	= (INODE *)(m_->inode_tab +tab_offset);
caller_bug(ALIGN(m_->bs, dst->i_size) == ALIGN(m_->bs, i_size))
	i_size = min(dst->i_size, i_size); // fix caller bug
	do {
		if (dst->i_size <= usizeof(dst->i_block)) {
			if (header_only)
				break;
			_inode_small_write (dst->i_block, data, i_size, pad);
			break;
		}

		// read Inode Block (i_block[15]) & Data Block (index)
u32 d_block_count
		= ALIGN(m_->bs, dst->i_size) / m_->bs;
unsigned cb
		= pow2_ge(usizeof(u32) * (d_block_count));
		if (m_->reserved.d_ii_block < cb) {
			m_->d_ii_block = (NULL == m_->d_ii_block)
			               ? (u32 *)malloc (cb)
			               : (u32 *)realloc (m_->d_ii_block, cb);
			m_->reserved.d_ii_block = cb;
		}
u32 *d_block
		= m_->d_ii_block +0;
		memcpy (d_block, dst->i_block,
		        usizeof(u32) * min(d_block_count, INNER_I_BLOCKS));
u32 n, s, d, t;
		_ii_block_calc_split (m_->bs, dst->i_size, &n, &s, &d, &t);
u32 ii_block_count
		= _ii_block_calc_needed (m_->bs, n, s, d, t);
unsigned law
		= m_->bs / usizeof(u32);
flow_bug(0 == s && 0 == ii_block_count
       || 0 < s && 1 == ii_block_count
       || 0 < d && 2 +ALIGN(law, d) / law == ii_block_count
       || 0 < t && 3 +law +ALIGN(law * law, t) / (law * law) == ii_block_count)
flow_bug(d_block_count < INNER_I_BLOCKS && n == d_block_count
                      || INNER_I_BLOCKS +s == d_block_count
                      || INNER_I_BLOCKS +law +d == d_block_count
                      || INNER_I_BLOCKS +law +law * law +t == d_block_count)
u32 *ii_block
		= m_->d_ii_block +d_block_count;
		if (0 < s || 0 < d || 0 < t)
			_ii_block_read (fd, dst->i_block,
			                s, d, t, d_block +INNER_I_BLOCKS);

		if (header_only)
			break;
		_inode_data_write (fd, d_block, data, i_size, pad);
	} while (0);
}

static u16 _dir_write_entry (void *dst, u32 inode,
                             u3 file_type, const char *name,
                             u32 parent_inode)
{
ext2_s *m_ = &s_singlton;

unsigned name_len
	= strlen (name);
caller_bug(name_len < 256)

u8 omitted_name_len
	= (u8)min(255, name_len); // NOTE: (*4)
u16 rec_len
	= uoffsetof(DIR_ENTRY, name) +ALIGN(4, omitted_name_len);

	if (NULL == dst)
		return rec_len; // estmating only

DIR_ENTRY *d
	= (DIR_ENTRY *)dst;
	d->inode     = inode;
	d->rec_len   = rec_len;
	d->name_len  = omitted_name_len;
	d->file_type = file_type;
#if __BYTE_ORDER == __LITTLE_ENDIAN
	memcpy (d->name, name, omitted_name_len);
#else
# error "big endian code not enough."
#endif
unsigned padding
	= PADDING(4, omitted_name_len);
	if (0 < padding)
		memset (d->name +omitted_name_len, 0x00, padding);

	if (FT_DIR == file_type && 0 < parent_inode) {
unsigned tab_offset
		= (parent_inode -1) * m_->s_inode_size; // NOTE: (*6)
INODE *dst
		= (INODE *)(m_->inode_tab +tab_offset);
		++dst->i_links_count;
	}

	return rec_len;
}

///////////////////////////////////////////////////////////////
// local

typedef struct {
	u16 bs;
	u32 s_inodes_count    ; // +000,4
	u32 s_blocks_count    ; // +004,4
	u32 s_blocks_per_group; // +020,4
	u16 s_inode_size      ; // +058,2
} FORMAT;

static void _estimate (u16 bs,
                       u32 needed_free_blocks,
                       u32 needed_free_inodes,
                       FORMAT *f)
{
	needed_free_blocks += RESERVED_FOR_RESCUE;
	needed_free_inodes += FIRST_INO -1; // NOTE: (*6)
//	needed_free_inodes += 1;            // NOTE: (*7)

u1 super_block_after_one_block
	= (0 < +0x400 / bs) ? TRUE : FALSE; 
const unsigned MAX_BITMAP_PER_GROUP
	= bs * 8;

struct {
	u32 s_inodes_count; // +000,4
} aligned;
	// estimating
u32 system, user = needed_free_blocks;
unsigned groups_count
	= ALIGN(MAX_BITMAP_PER_GROUP,
	        max(needed_free_inodes, needed_free_blocks))
	      / MAX_BITMAP_PER_GROUP;
	--groups_count;
	do {
		++groups_count;
		aligned.s_inodes_count = ALIGN(groups_count * 8,
		                               needed_free_inodes);
const u32 s_inodes_per_group // +028,4
		= aligned.s_inodes_count / groups_count;

		system = 0;
unsigned g, g_having_next_sb = 0; // 0, 1, 3, 5, 7, ...
		for (g = 0; g < groups_count; ++g) {
			// (One Block &) Super Block
u1 insert_super_block
			= (g == g_having_next_sb) ? TRUE : FALSE;
			if (insert_super_block) {
				if (0 == g && super_block_after_one_block)
					++system;
				++system;
				g_having_next_sb = _super_block_get_next_group (g);
			}
			// Block Group Descriptor Table
			system += ALIGN(bs, usizeof(GROUP) * groups_count)
			              / bs;
			// Block Bitmap
			++system;
			// Inode Bitmap
			++system;
			// Inode Table
			system += ALIGN(bs, INODE_SIZE * s_inodes_per_group)
			              / bs;

		}
	} while (groups_count * MAX_BITMAP_PER_GROUP < system +user);

	// result
	f->bs = bs;
	f->s_inodes_count     = aligned.s_inodes_count; // +000,4
	f->s_blocks_count     = ALIGN(8, system +user); // +004,4
	f->s_blocks_per_group = MAX_BITMAP_PER_GROUP  ; // +020,4
	f->s_inode_size       = INODE_SIZE            ; // +058,2
}

static void _create (const FORMAT *f)
{
ext2_s *m_ = &s_singlton;

spec_bug(4096 == f->bs || 1024 == f->bs)
caller_bug(0 < f->s_blocks_count)

unsigned needed, padding, cb;
	// Block Bitmap (reset)
	needed = f->s_blocks_count, padding = PADDING(32, needed);
	cb = (needed +padding) / 8;
	if (m_->reserved.block_map < cb) {
		m_->block_map = (NULL == m_->block_map)
		              ? (u8 *)malloc (pow2_ge(cb))
		              : (u8 *)realloc (m_->block_map, pow2_ge(cb));
		m_->reserved.block_map = pow2_ge(cb);
	}
	memset (m_->block_map, 0, ALIGN(8, needed) / 8);
	if (0 < padding)
		_bpp1le_fill (m_->block_map, +needed, padding); // NOTE: (*2)

	// Inode Bitmap (reset)
	needed = f->s_inodes_count, padding = PADDING(32, needed);
	cb = (needed +padding) / 8;
	if (m_->reserved.inode_map < cb) {
		m_->inode_map = (NULL == m_->inode_map)
		              ? (u8 *)malloc (pow2_ge(cb))
		              : (u8 *)realloc (m_->inode_map, pow2_ge(cb));
		m_->reserved.inode_map = pow2_ge(cb);
	}
	memset (m_->inode_map, 0, ALIGN(8, needed) / 8);
	if (0 < padding)
		_bpp1le_fill (m_->inode_map, +needed, padding); // NOTE: (*2)

	// Inode Table (reset)
	cb = f->s_inodes_count * f->s_inode_size;
	if (m_->reserved.inode_tab < cb) {
		m_->inode_tab = (NULL == m_->inode_tab)
		              ? (u8 *)malloc (pow2_ge(cb))
		              : (u8 *)realloc (m_->inode_tab, pow2_ge(cb));
		m_->reserved.inode_tab = pow2_ge(cb);
	}
	memset (m_->inode_tab, 0, cb);

	// groups_count, s_inodes_per_group
caller_bug(0 == (7 & f->s_blocks_per_group)) // NOTE: (*8)
unsigned groups_count
	= ALIGN(f->s_blocks_per_group, f->s_blocks_count)
	      / f->s_blocks_per_group;
caller_bug(f->s_inodes_count / groups_count * groups_count
        == f->s_inodes_count) // can't use '%', alternative
u32 s_inodes_per_group
	= ALIGN(groups_count, f->s_inodes_count)
	      / groups_count;
caller_bug(0 == (7 & s_inodes_per_group)) // NOTE: (*8)

	// Block Group Descriptor Table (reset)
	cb = usizeof(GROUP) * groups_count;
	if (m_->reserved.groups < cb) {
		m_->groups = (NULL == m_->groups)
		           ? (GROUP *)malloc (pow2_ge(cb))
		           : (GROUP *)realloc (m_->groups, pow2_ge(cb));
		m_->reserved.groups = pow2_ge(cb);
	}
	memset (m_->groups, 0, cb);
unsigned g;
	for (g = 0; g < groups_count; ++g) {
		m_->groups[g].bg_free_blocks_count = f->s_blocks_per_group;
		m_->groups[g].bg_free_inodes_count =    s_inodes_per_group;
		m_->groups[g].bg_pad = 0x0004;
	}
	m_->groups[g -1].bg_free_blocks_count
	-= PADDING(f->s_blocks_per_group, f->s_blocks_count);
	m_->groups[g -1].bg_free_inodes_count
	-= PADDING(   s_inodes_per_group, f->s_inodes_count);

	//
	m_->s_blocks_per_group = f->s_blocks_per_group;

	// initial allocating blocks
u1 super_block_after_one_block
	= (0 < +0x400 / f->bs) ? TRUE : FALSE; 
unsigned g_having_next_sb = 0; // 0, 1, 3, 7, ...
	for (g = 0; g < groups_count; ++g) {
u32 block
		= g * f->s_blocks_per_group;
u1 insert_super_block
		= (g == g_having_next_sb) ? TRUE : FALSE;
		if (insert_super_block) {
			if (super_block_after_one_block) {
				_block_alloc_naked (block, 1);
				++block;
			}
			_block_alloc_naked (block, 1);
			++block;

			g_having_next_sb = _super_block_get_next_group (g);
		}
u32 group_desc_blocks
		= ALIGN(f->bs, usizeof(GROUP) * groups_count)
		      / f->bs;
u32 inode_blocks
		= ALIGN(f->bs, f->s_inode_size * s_inodes_per_group)
		      / f->bs;
		_block_alloc_naked (block,
		                    group_desc_blocks
		                    +2 +inode_blocks);
		block += group_desc_blocks;
		m_->groups[g].bg_block_bitmap = block +0;
		m_->groups[g].bg_inode_bitmap = block +1;
		m_->groups[g].bg_inode_table  = block +2;
	}

	// for _super_block_make() in _commit() in _authoring()
	m_->bs = f->bs;
	m_->s_inodes_count     = f->s_inodes_count    ; // +000,4
	m_->s_blocks_count     = f->s_blocks_count    ; // +004,4
	m_->s_blocks_per_group = f->s_blocks_per_group; // +020,4
	m_->s_inode_size       = f->s_inode_size      ; // +058,2

	// Inode Bitmap
	// Block Group Descriptor Table (.bg_free_inodes_count)
u32 inode;
	_inode_alloc_naked (inode = 1, ROOT_INO -1, 0); // NOTE: (*9)
	_inode_alloc_naked (inode = ROOT_INO +1,
	                    FIRST_INO -(ROOT_INO +1), 0); // NOTE: (*9)
}

static void _commit (int fd, u32 s_wtime)
{
ext2_s *m_ = &s_singlton;

	// prologue
SUPER_BLOCK sb;
	_super_block_make (&sb, s_wtime);
u32 bs
	= 1 << sb.s_log_block_size +10;
u1 super_block_after_one_block
	= (0 < +0x400 / bs) ? TRUE : FALSE; 
unsigned groups_count
	= ALIGN(sb.s_blocks_per_group, sb.s_blocks_count)
	      / sb.s_blocks_per_group;
flow_bug(groups_count <= 0x10000) // for "s_block_group_nr"

	// write EXT2 system block per each group
unsigned g, g_having_next_sb = 0; // 0, 1, 3, 7, ...
	for (g = 0; g < groups_count; ++g) {
u32 block
		= g * sb.s_blocks_per_group;

		// (One Block &) Super Block (write)
u1 insert_super_block
		= (g == g_having_next_sb) ? TRUE : FALSE;
		if (insert_super_block) {
#if __BYTE_ORDER != __LITTLE_ENDIAN
			//_endian_swap_super_block (&sb);
#error "big endian code not enough."
#endif
			sb.s_block_group_nr = (u16)g;
			if (0 == g && super_block_after_one_block) {
				_block_write (fd, block, NULL, 0, 0x00); // Boot Sector
				++block;
				_block_write (fd, block, &sb, usizeof(sb), 0x00);
				++block;
			}
			else if (0 == g /*&& !super_block_after_one_block*/) {
spec_bug(0x400 == usizeof(SUPER_BLOCK)) // == bs
u8 mix[0x400 * 2];
				memset (mix +0x000, 0x00, 0x400);
				memcpy (mix +0x400, &sb, usizeof(sb));
				_block_write (fd, block, mix, 0x400 * 2, 0x00);
				++block;
			}
			else /*if (0 < g)*/ {
				if (super_block_after_one_block)
					++block;
				_block_write (fd, block, &sb, usizeof(sb), 0x00);
				++block;
			}
#if __BYTE_ORDER != __LITTLE_ENDIAN
			//_endian_swap_super_block (&sb);
# error "big endian code not enough."
#endif

			g_having_next_sb = _super_block_get_next_group (g);
		}

		// Block Group Descriptor Table (write)
unsigned group_desc_size
		= usizeof(GROUP) * groups_count;
#if __BYTE_ORDER != __LITTLE_ENDIAN
		//_endian_swap_group_desc (m_->groups, groups_count);
# error "big endian code not enough."
#endif
		_block_write (fd, block,
		              m_->groups, group_desc_size, 0x00);
#if __BYTE_ORDER != __LITTLE_ENDIAN
		//_endian_swap_group_desc (m_->groups, groups_count);
# error "big endian code not enough."
#endif
		block += ALIGN(bs, group_desc_size)
		             / bs;

unsigned i, j;
		// Block Bitmap (write)
flow_bug(block == m_->groups[g].bg_block_bitmap)
flow_bug(0 == (7 & sb.s_blocks_count)) // NOTE: (*8)
flow_bug(0 == (7 & sb.s_blocks_per_group)) // NOTE: (*8)
		i =      g     * sb.s_blocks_per_group;
		j = min((g +1) * sb.s_blocks_per_group,
		        sb.s_blocks_count);
		_block_write (fd, m_->groups[g].bg_block_bitmap,
		              &m_->block_map[i / 8], (j -i) / 8, 0xff);
		++block;

		// Inode Bitmap (write)
flow_bug(block == m_->groups[g].bg_inode_bitmap)
flow_bug(0 == (7 & sb.s_inodes_count)) // NOTE: (*8)
flow_bug(0 == (7 & sb.s_inodes_per_group)) // NOTE: (*8)
		i =      g     * sb.s_inodes_per_group;
		j = min((g +1) * sb.s_inodes_per_group,
		        sb.s_inodes_count);
		_block_write (fd, m_->groups[g].bg_inode_bitmap,
		              &m_->inode_map[i / 8], (j -i) / 8, 0xff);
		++block;

		// Inode Table (write)
flow_bug(block == m_->groups[g].bg_inode_table)

		i =      g     * sb.s_inodes_per_group;
		j = min((g +1) * sb.s_inodes_per_group,
		        sb.s_inodes_count);
#if __BYTE_ORDER != __LITTLE_ENDIAN
		//_endian_swap_inode_tab (&m_->inode_tab[i * sb.s_inode_size], groups_count);
# error "big endian code not enough."
#endif
		_block_write (fd, m_->groups[g].bg_inode_table,
		              &m_->inode_tab[i * sb.s_inode_size],
		              (j -i) * sb.s_inode_size, 0x00);
#if __BYTE_ORDER != __LITTLE_ENDIAN
		//_endian_swap_inode_tab (&m_->inode_tab[i * sb.s_inode_size], groups_count);
# error "big endian code not enough."
#endif
	}

	// truncate (if it's needed)
	if (m_->written_block_end < m_->s_blocks_count) {
u8 kick_expanding = 0x00;
		lseek (fd, m_->s_blocks_count * m_->bs -1, SEEK_SET);
		write2 (fd, &kick_expanding, 1);
	}
}

///////////////////////////////////////////////////////////////
// public

static void _authoring (int fd,
                        u32 s_wtime,
                        u1 (*enumerate) (const void **s,
                                         unsigned *n,
                                         const char **path,
                                         u32 *i_ctime,
                                         void *priv),
                        void *priv)
{
ext2_s *m_ = &s_singlton;

u32 needed_blocks = 0; u32 needed_inodes = 0;

	// rootdir('/'): estimate MUST
unsigned rootdir_len
	= 8 +ALIGN(4, 1)  // 1='.'
	+ 8 +ALIGN(4, 2); // 2='..'
	++needed_inodes;

u16 bs
	= AUTHORING_BLOCK_SIZE;
u1 r;
	do {
const char *path = ""; unsigned file_len = 0; u32 i_ctime = 0;
		r = enumerate (NULL, &file_len, &path, NULL, priv);
		if (NULL == path /*&& EXT2_ENUM_STOP == r*/)
			break; // nothing item

u32 d_block_count
		= ALIGN(bs, file_len) / bs;
u32 n, s, d, t;
		_ii_block_calc_split (bs, file_len, &n, &s, &d, &t);
u32 ii_block_count
		= _ii_block_calc_needed (bs, n, s, d, t);

		++needed_inodes;
		needed_blocks += d_block_count +ii_block_count;

		// rootdir('/'): estimate EACH FILE
unsigned adding
		= _dir_write_entry (NULL, 0, 0, path, 0);
caller_bug(adding <= bs)
		if (PADDING(bs, rootdir_len) < adding)
			rootdir_len += PADDING(bs, rootdir_len);
		rootdir_len += adding;
	} while (EXT2_ENUM_CONTINUE == r);
	// rootdir('/'): estimate ALIGNMENT
	if (usizeof(u32) * I_BLOCK_COUNT < rootdir_len)
		needed_blocks += ALIGN(bs, rootdir_len) / bs;

FORMAT f;
	_estimate (bs, needed_blocks, needed_inodes, &f);
	_create (&f);

	// Inode Table: COMMIT rootdir('/')
INODE root;
	memset (&root, 0, usizeof(INODE));
	root.i_mode = S_IFDIR|0111|AUTHORING_PERMISSION;
	root.i_uid  = AUTHORING_UID;
	root.i_size = ALIGN(bs, rootdir_len);
	root.i_atime = s_wtime;
	root.i_ctime = s_wtime;
	root.i_mtime = s_wtime;
	root.i_dtime = 0;
	root.i_gid  = AUTHORING_GID;
	root.i_links_count = 0;
	root.i_generation = 0; // PENDING: right specification
u32 d_block_count
	= ALIGN(bs, rootdir_len) / bs;
u32 n, s, d, t;
	_ii_block_calc_split (bs, ALIGN(bs, rootdir_len), &n, &s, &d, &t);
u32 ii_block_count
	= _ii_block_calc_needed (bs, n, s, d, t);
	root.i_blocks = (d_block_count +ii_block_count) * (bs / 512);
	_inode_create (fd, ROOT_INO, &root, NULL, 0);

unsigned cb
	= pow2_ge(root.i_size);
	if (m_->reserved.rootdir < cb) {
		m_->rootdir = (NULL == m_->rootdir)
		            ? (u8 *)malloc (cb)
		            : (u8 *)realloc (m_->rootdir, cb);
		m_->reserved.rootdir = cb;
	}
DIR_ENTRY *prev; u8 *end, *begin; u32 parent_ino;
	end = begin = m_->rootdir; parent_ino = ROOT_INO;

	// rootdir('/'): append MUST
	end += _dir_write_entry (end, ROOT_INO, FT_DIR, ".",
	                         parent_ino);
	prev = (DIR_ENTRY *)end;
	end += _dir_write_entry (end, ROOT_INO, FT_DIR, "..",
	                         parent_ino);

	do {
const void *data;
const char *path = ""; unsigned file_len = 0; u32 i_ctime = 0;
		r = enumerate (&data, &file_len, &path, &i_ctime, priv);
		if (NULL == path /*&& EXT2_ENUM_STOP == r*/)
			break; // nothing enumerated

		// Inode Table: commit EACH FILE
INODE file;
		memset (&file, 0, usizeof(INODE));
		file.i_mode = S_IFREG|AUTHORING_PERMISSION;
		file.i_uid  = AUTHORING_UID;
		file.i_size = file_len;
		file.i_atime = i_ctime;
		file.i_ctime = i_ctime;
		file.i_mtime = i_ctime;
		file.i_dtime = 0;
		file.i_gid  = AUTHORING_GID;
		file.i_links_count = 1;
		file.i_generation = 0; // PENDING: right specification
u32 d_block_count
		= ALIGN(bs, file_len) / bs;
		_ii_block_calc_split (bs, file_len, &n, &s, &d, &t);
u32 ii_block_count
		= _ii_block_calc_needed (bs, n, s, d, t);
		file.i_blocks = (d_block_count +ii_block_count) * (bs / 512);
u32 inode
		= _inode_create (fd, 0, &file, data, 0x00);

		// rootdir('/'): pre-append EACH FILE
unsigned adding
		= _dir_write_entry (NULL, 0, 0, path, 0);
caller_bug(adding <= bs)
unsigned available
		= PADDING(bs, (unsigned)(end -begin));
		if (available < adding) {
			prev->rec_len += available;
			memset (end, 0x00, available);
			end += available;
		}
flow_bug(end +adding <= begin +rootdir_len)
		// rootdir('/'): append EACH FILE
		prev = (DIR_ENTRY *)end;
		end += _dir_write_entry (end, inode, FT_FILE, path,
		                         parent_ino);
	} while (EXT2_ENUM_CONTINUE == r);
flow_bug(end == begin +rootdir_len)

flow_bug(ALIGN(bs, rootdir_len) == root.i_size)
	// rootdir('/'): padding ALIGNMENT
unsigned padding
	= PADDING(bs, rootdir_len);
	if (0 < padding) {
		prev->rec_len += padding;
		memset (begin +rootdir_len, 0x00, padding);
	}
	// Data Block: COMMIT rootdir('/')
	_inode_modify (fd, ROOT_INO,
	               begin, ALIGN(bs, rootdir_len), 0x00);

	// system blocks: COMMIT
	_commit (fd, s_wtime);

	// TODO: memory allocation management
}

///////////////////////////////////////////////////////////////
// readability sugar

static const READABILITY_SUGAR_EXT2 _ext2 = {
	.authoring = _authoring,
};
const READABILITY_SUGAR_EXT2 *ext2 = &_ext2;

///////////////////////////////////////////////////////////////
// footnote

/* NOTE: (*1)
   If you often access EXT2 image on storage (HDD, SSD, ...)
   not on ramdisk, 4KB setting might be better (for AFD).

   NOTE: (*2)
   If "offset" mod 32 isn't 0 nor 25..31, you has to ensure
   that ((u8 *)bpp1_)[offset / 32 * 4 +3] is writable.
   This code writes memory per 32bits alignment for prefering
   performance. If it's bad for you, you're supposed to be
   fix terminating code.
  (It might be better to fix 64bits alignment for considering
   present memory architecture)

   PENDING: (*3)
   This module doesn't handle this error.
   This error is just only caused by uncommon authoring that
   any of file has size over 17.2GB.
  (because least block-size is over 1KB)
   This module doesn't support this uncommon authoring.

   NOTE: (*4)
   Revision 1 allows 0-255 length only.

   NOTE: (*5)
   The test of this logic is pending.
   Even if block size equals 1KB(minimum), less than 67MB file
   never runs this logic.
   Even at full-color(24bits) WUXGA(1920 x 1200) bitmap image,
   file size is less than 7MB.
  (67,383,296 = 1024 * (12 +(1024 / 4) +(1024 / 4)^2)

   NOTE: (*6)
   inode is 1 origin

   NOTE: (*7)
   This module doesn't support "lost+found" directory.

   NOTE: (*8)
   At _commit(), bitmap will be simply devided per byte
   not per bit into each group.

   NOTE: (*9)
	_inode_create(inode#2 '/' directory) must be firstly
   called. */
