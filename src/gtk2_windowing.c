/* SPDX-License-Identifier: AGPL-3.0 */
/*
 *  cmdg/src/gtk2_windowing.c
 *
 * Copyright (C) 2014-2015, 2019-2023, 2026  mb3h
 * (This code is a part of the "cmdg" project.)
 */
#define _POSIX_C_SOURCE 200809L /* POSIX.1-2008 strdup vdprintf
#define _POSIX_C_SOURCE 200112L  * POSIX.1-2001 strtoul readlink
#define _POSIX_C_SOURCE 199309L  * POSIX.1b-1993 nanosleep */
#include <features.h>
//#include <endian.h>
#include <stdint.h>

#include "pseudo_vt100.h"

#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h> // GDK_Escape
#include "gtk2_windowing.h"
#include "on_ptout.h"
#include "gtk2_font.h"
#include "text_backlog.h"
#include "image_backlog.h"
#include "workdir.h"
#include "memory_usage.h"

#include <stdbool.h>
#include <stdlib.h> // exit
#include <string.h>
#include <errno.h>
#include <fcntl.h> // open
//#include <unistd.h> // lseek write
typedef uint32_t u32, u24;
typedef  uint8_t u8, u1, u6;
typedef uint16_t u16, u9, u10, u12;
typedef uint64_t u64, u40;
typedef  int32_t s32;

#define min(a,b) ((a) < (b) ? (a) : (b))
#define max(a,b) ((a) < (b) ? (b) : (a))
#define usizeof(x) (unsigned)sizeof(x) // part of 64bit supports.
#define ustrlen(x) (unsigned)strlen(x) // part of 64bit supports.
#define arraycountof(x) (sizeof(x)/(sizeof((x)[0])))

#define swap(a, b, type__) do { type__ t__; t__ = a, a = b, b = t__; } while (0)
#define   ALIGN(a,x) ((x)+(a)-1 - ((x)+(a)-1)%(a))
#define PADDING(a,x) (    (a)-1 - ((x)+(a)-1)%(a))

#define RGB24(r,g,b) (0xff0000 & (r) << 16 \
                    | 0x00ff00 & (g) << 8 \
                    | 0x0000ff & (b))
#define MONO(w) RGB24(w,w,w)
///////////////////////////////////////////////////////////////
// configuration

#define    IDLE_INTERVAL_MS   16 // [ms] (near 60Hz)
#define SHOWMEM_INTERVAL_MS 2000 // [ms]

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

#define unexpected assert
#define caller_bug assert
#define   flow_bug assert

///////////////////////////////////////////////////////////////
// helper

static void _gdk_color_from_rgb24 (GdkColor *dst, u24 rgb24)
{
	dst->pixel = rgb24;
	dst->red   = 0x101 * (0xff & rgb24 >> 16);
	dst->green = 0x101 * (0xff & rgb24 >>  8);
	dst->blue  = 0x101 * (0xff & rgb24      );
}

static GtkWindow *_gtk_widget_get_root_window (GtkWidget *widget)
{
caller_bug(widget)

GtkWidget *existed = NULL, *new_checked = widget;
	while (new_checked) {
		existed = new_checked;

		if (GTK_IS_MENU(existed)) {
		//	new_checked = GTK_MENU(existed)->parent_menu_item;
GtkMenu *child_menu = GTK_MENU(existed);
			new_checked = gtk_menu_get_attach_widget (child_menu);
		}
		else
			new_checked = gtk_widget_get_parent (existed);
	}

GtkWindow *root_window
	= GTK_WINDOW(existed);
	return root_window;
}

static u24 _gtk_menu_get_bgcl24 (GtkWidget *widget)
{
GtkStyle *st
	= widget->style;
flow_bug(st->bg_gc[GTK_STATE_NORMAL])
	if (NULL == st->bg_gc[GTK_STATE_NORMAL])
		return 0x000000;

u24 bgcl24
	= 0xff0000 & st->bg[GTK_STATE_NORMAL].red   << 8
	| 0x00ff00 & st->bg[GTK_STATE_NORMAL].green
	| 0x0000ff & st->bg[GTK_STATE_NORMAL].blue  >> 8;
	return bgcl24;
}

///////////////////////////////////////////////////////////////
// utility

typedef struct {
	unsigned long_tick;
	unsigned short_tick;
	unsigned tick;
} trans_timer_s;

static void _trans_timer_ctor (trans_timer_s *m_,
                               unsigned short_tick,
                               unsigned long_tick)
{
	m_->short_tick = short_tick;
	m_->long_tick = long_tick;
	m_->tick = 0;
}

static bool _trans_timer_feed (trans_timer_s *m_)
{
	m_->tick += m_->short_tick;
	if (m_->tick < m_->long_tick)
		return false;
	m_->tick %= m_->long_tick;
	return true;
}

///////////////////////////////////////////////////////////////
// singlton memory

typedef struct {
	trans_timer_s idle2showmem;
	char *save_text_path;
	char *save_image_path;
	bool (*on_key_gdk2) (u16 keycode, u1 is_keydown);
	GtkWindow *app;
	GtkVBox *vbox;
	GtkDrawingArea *da;
	GtkDrawingArea *da_statusbar;
	PangoLayout *da_statusbar_layout;
	GtkMenuBar *menubar;
	void (*on_gui_resized) (u12 da_width, u12 da_height);
	u16 da_width;
	u16 da_height;
	u8 menubar_height;
	u8 da_statusbar_height;
	u8 is_gdk_exposed_app       :1;
	u8 is_gdk_exposed_vbox      :1;
//	u8 is_gdk_exposed_menubar   :1;
	u8 is_gdk_exposed_statusbar :1;
	u8 is_da_resizing_started   :1;
	u8 is_backlog_mode          :1;
	u8 padding                  :3;
	u8 statusbar_lf_width;
	u8 statusbar_lf_height;
	u24 statusbar_bgcl24;
	bool is_waiting_idle;
	bool app_destroyed;
#ifdef __i386__
//	u8 align4_padding[];
#else //def __x86_64__
	u8 align8_padding[5];
#endif
} gtk2_windowing_s;

static gtk2_windowing_s s_singlton = {0};

///////////////////////////////////////////////////////////////
// GTK+ event callback (GTK+ thread)

static void _calc_da_size_supposed_from_vbox (GtkVBox *vbox,
                                              int *true_da_width,
                                              int *true_da_height)
{
gtk2_windowing_s *m_ = &s_singlton;

int vbox_width, vbox_height; // NOTE: (*1)
	vbox_width = gdk_window_get_width (GTK_WIDGET(vbox)->window);
	vbox_height = gdk_window_get_height (GTK_WIDGET(vbox)->window);

	if (true_da_width)
		*true_da_width = vbox_width;
	if (true_da_height)
		*true_da_height = vbox_height -m_->menubar_height
		                              -m_->da_statusbar_height;
}

static gboolean _on_idle (gpointer da)
{
gtk2_windowing_s *m_ = &s_singlton;

	if (m_->is_gdk_exposed_app
	 || m_->is_gdk_exposed_vbox
//	 || m_->is_gdk_exposed_menubar
	 || m_->is_gdk_exposed_statusbar) {
int true_da_width, true_da_height;
	_calc_da_size_supposed_from_vbox (m_->vbox, &true_da_width, &true_da_height);
u1 not_fitted_vbox = !(true_da_width == m_->da_width
                    && true_da_height == m_->da_height)
                    ? 1 : 0;
		if (not_fitted_vbox) {
			if (!m_->is_da_resizing_started) {
				gtk_widget_set_size_request (GTK_WIDGET(m_->da), true_da_width, true_da_height);
				m_->is_da_resizing_started = 1;
			}
		}
	}
	m_->is_gdk_exposed_app       =
	m_->is_gdk_exposed_vbox      =
//	m_->is_gdk_exposed_menubar   =
	m_->is_gdk_exposed_statusbar = 0;

//_lock()
char buf[1024]; int got;
	while (1) {
		got = pseudo_vt100->read_output (buf, usizeof(buf));
		if (! (0 < got))
			break;
		on_ptout->write_output (buf, got);
	}
bool end_of_ptio_reading
	= (-1 == got && EIO == errno) ? true : false;
bool needed_to_wait
	= (-1 == got && EWOULDBLOCK == errno) ? true : false;
unexpected(end_of_ptio_reading || needed_to_wait)

	if (end_of_ptio_reading && !m_->app_destroyed) {
		m_->app_destroyed = true;
		gtk_widget_destroy (GTK_WIDGET(m_->app));
	}

	m_->is_waiting_idle = false;
//_unlock()

	return G_SOURCE_REMOVE;
}

static gboolean _on_timer (gpointer da)
{
gtk2_windowing_s *m_ = &s_singlton;

	if (!m_->is_waiting_idle) {
//_lock()
bool is_success = false;
	if (0 < g_idle_add (_on_idle, (gpointer)da))
		is_success = true;
unexpected(is_success)
	if (is_success)
		m_->is_waiting_idle = true;

	if (_trans_timer_feed (&m_->idle2showmem)) {
GdkWindow *window
		= GTK_WIDGET(m_->da_statusbar)->window;
		gdk_window_invalidate_rect (window, NULL, FALSE);
	}
//_unlock()
	}
	return G_SOURCE_CONTINUE;
}

static GtkMenuBar *_get_menubar (GtkWindow *app)
{
	// GtkWindow -> (children) -> GtkVBox
GList *root_widgets
	= gtk_container_get_children (GTK_CONTAINER(app));
unexpected(GTK_IS_VBOX(root_widgets->data))

	// GtkVBox -> (children) -> GtkMenuBar
GtkVBox *vbox
	= GTK_VBOX(root_widgets->data);
GList *vbox_widgets
	= gtk_container_get_children (GTK_CONTAINER(vbox));
unexpected(GTK_IS_MENU_BAR(vbox_widgets->data))

	return GTK_MENU_BAR(vbox_widgets->data);
}

// GDK_CONFIGURE(13)
static void _on_configure (GtkWidget *app, GdkEventConfigure *event, gpointer data)
{
gint x, y;
	gtk_window_get_position (GTK_WINDOW(app),
	                         &x, &y); // ATTENTION: (*2)
gtk2_windowing_s *m_ = &s_singlton;

GtkMenuBar *menubar
	= _get_menubar (GTK_WINDOW(app));
bool just_after_show_all
	= (0 == m_->menubar_height) ? true : false;
	if (just_after_show_all)
		m_->menubar_height 
		= gdk_window_get_height (GTK_WIDGET(menubar)->window);
}

// GDK_DESTROY(1)
static void _on_destroy (GtkWidget *app, gpointer data)
{
	gtk_main_quit ();
}

// GDK_EXPOSE(2)
/* return TRUE  (>= GTK+3.0: = GDK_EVENT_STOP)
   return FALSE (>= GTK+3.0: = GDK_EVENT_PROPAGATE) */
static gint _on_expose_app (GtkWidget *app,
                            GdkEventExpose *event,
                            gpointer data)
{
gtk2_windowing_s *m_ = &s_singlton;

	m_->is_gdk_exposed_app = 1;
	return FALSE;
}

static gint _on_expose_vbox (GtkWidget *vbox,
                             GdkEventExpose *event,
                             gpointer data)
{
gtk2_windowing_s *m_ = &s_singlton;

	m_->is_gdk_exposed_vbox = 1;
	return FALSE;
}

static gint _on_expose_menubar (GtkWidget *menubar,
                                GdkEventExpose *event,
                                gpointer data)
{
gtk2_windowing_s *m_ = &s_singlton;

//	m_->is_gdk_exposed_menubar = 1;
	return FALSE;
}

static gint _on_expose_da (GtkWidget *da,
                           GdkEventExpose *event,
                           gpointer data)
{

gtk2_windowing_s *m_ = &s_singlton;

bool first_exposed_after_gtk_widget_show_all
	= (0 == m_->da_width && 0 == m_->da_height) ? true : false;
	if (first_exposed_after_gtk_widget_show_all) {
		m_->da_width = event->area.width;
		m_->da_height = event->area.height;
	}

int true_da_width, true_da_height;
	_calc_da_size_supposed_from_vbox (m_->vbox, &true_da_width, &true_da_height);
u1 not_fitted_vbox = !(true_da_width == m_->da_width
                    && true_da_height == m_->da_height)
                    ? 1 : 0;
u1 is_full_exposed = (0 == event->area.x
                   && 0 == event->area.y
                   && true_da_width == event->area.width
                   && true_da_height == event->area.height)
                   ? 1 : 0;
	if (not_fitted_vbox) {
		// 1st: resizing start -> GTK+
		if (!m_->is_da_resizing_started) {
			gtk_widget_set_size_request (GTK_WIDGET(m_->da), true_da_width, true_da_height);
			m_->is_da_resizing_started = 1;
			return TRUE; // GDK_EVENT_STOP
		}
		// 2nd: ignore exposing by system menu closed
u1 caused_by_system_menu_closing = !is_full_exposed;
		if (caused_by_system_menu_closing)
			return TRUE; // GDK_EVENT_STOP
		// 3rd: resizing completed
u1 da_resizing_finished = is_full_exposed;
		if (da_resizing_finished) {
			m_->is_da_resizing_started = 0;
			if (m_->on_gui_resized)
				m_->on_gui_resized (true_da_width, true_da_height);

unexpected(0 < true_da_width && true_da_width < 0x10000)
unexpected(0 < true_da_height && true_da_height < 0x10000)
			m_->da_width = true_da_width;
			m_->da_height = true_da_height;
			// fall through for drawing to GDK+(cairo)
		}
	}

GdkGC *fgcl_gc
	= da->style->text_gc[da->state];
	on_ptout->draw_to_gdk2 (event->area.x, event->area.y,
	                        event->area.width,
	                        event->area.height,
	                        event->window, fgcl_gc);

	return TRUE; // GDK_EVENT_STOP
}

// parallel available: 4
static const char *_bytes_size_tostr (unsigned n)
{
static char s_text[4][7 +1 +8]; // 7='100.0MB' 8=margin
static unsigned s_i = 0;
unsigned i
	= ++s_i % 4;

int c;
	if (n < 0x100000)
		c = 'K';
	else
		c = 'M', n /= 0x400;

	sprintf (s_text[i], "%d.%d%cB",
	         n / 1024, (n % 1024) * 10 / 1024, c);

	return s_text[i];
}

static void _draw_memory_usage (GdkWindow *window,
                                GdkGC *fgcl_gc,
                                PangoLayout *layout,
                                int exposed_x,
                                int exposed_width)
{
gtk2_windowing_s *m_ = &s_singlton;

u24 fgcl24 = MONO(0);

cairo_t *cr
	= gdk_cairo_create (GDK_DRAWABLE(window));

GdkColor fgcl;
	_gdk_color_from_rgb24 (&fgcl, fgcl24);

	// PangoLayout: text
char s[6 +7 +8 +7 +1 +35]; // 7='100.0MB' 35=margin
	sprintf (s, "text: %s image: %s",
	         _bytes_size_tostr (textlog_usage->get()),
	         _bytes_size_tostr (imagelog_usage->get()));
unsigned n
	= ustrlen (s);

static const unsigned edge_pitch = 1;
unsigned drawable_begin = edge_pitch;
unsigned drawable_end
	= gdk_window_get_width (window) -edge_pitch;

	// fit to drawable width
int delta
	= max(drawable_begin, exposed_x)
	                     -exposed_x;
	if (0 < delta)
		exposed_x += delta, exposed_width -= delta;
	exposed_width = min(drawable_end, exposed_x +exposed_width)
	                                 -exposed_x;

	// alignment to font width
	delta = PADDING(m_->statusbar_lf_width, drawable_end -exposed_x);
	exposed_x -= delta, exposed_width += delta;
	if (exposed_x < drawable_begin)
		exposed_x += m_->statusbar_lf_width,
		exposed_width -= m_->statusbar_lf_width;
	exposed_width += PADDING(m_->statusbar_lf_width, exposed_width);
flow_bug(exposed_x +exposed_width <= drawable_end)

	//
unsigned supposed_to_draw
	= (unsigned)(drawable_end -exposed_x) / m_->statusbar_lf_width;
unsigned skip = 0;
	if (supposed_to_draw <= n)
		skip = n -supposed_to_draw;
	else if (n <= supposed_to_draw -exposed_width / m_->statusbar_lf_width)
		return;
	else /*if (n < supposed_to_draw)*/ {
unsigned text_not_drawn
		= supposed_to_draw -n;
		exposed_x     += text_not_drawn * m_->statusbar_lf_width;
		exposed_width -= text_not_drawn * m_->statusbar_lf_width;
	}

	// PangoLayout: text
	pango_layout_set_text (layout, s +skip,
	                       exposed_width / m_->statusbar_lf_width);

	// PangoLayout: background color
PangoAttrList *attr_list
	= pango_attr_list_new ();
GdkColor bgcl;
	_gdk_color_from_rgb24 (&bgcl, m_->statusbar_bgcl24);
PangoAttribute *attr
	= pango_attr_background_new (bgcl.red, bgcl.green,
	                             bgcl.blue);
	pango_attr_list_insert (attr_list, attr);
	pango_layout_set_attributes (layout, attr_list);
	pango_attr_list_unref (attr_list);

	// GdkGC: text color
	gdk_gc_set_foreground (fgcl_gc, &fgcl);

	// gdk: drawing
gint y
	= max(m_->da_statusbar_height,
	      m_->statusbar_lf_height +edge_pitch * 2)
	-    (m_->statusbar_lf_height +edge_pitch);
	gdk_draw_layout (GDK_DRAWABLE(window),
	                 fgcl_gc,
	                 exposed_x, y, layout);

	cairo_destroy (cr);
}

static void _draw_backlog_mode (GdkWindow *window,
                                GdkGC *fgcl_gc,
                                PangoLayout *layout,
                                int exposed_x,
                                int exposed_width)
{
gtk2_windowing_s *m_ = &s_singlton;

static const unsigned edge_pitch = 1;
static const char *mode_cstr = "backlog";
int drawing_x = 0;
int drawing_width
	= m_->statusbar_lf_width * ustrlen(mode_cstr) +edge_pitch * 2;
	if (drawing_x +drawing_width <= exposed_x)
		return;
	if (exposed_x +exposed_width <= drawing_x)
		return;

	// normal mode
	if (!m_->is_backlog_mode)
		return;

	// backlog mode
u24 fgcl24 = MONO(0);
cairo_t *cr
	= gdk_cairo_create (GDK_DRAWABLE(window));

	// PangoLayout: text
	pango_layout_set_text (layout, mode_cstr, ustrlen(mode_cstr));

	// PangoLayout: background color
PangoAttrList *list
	= pango_attr_list_new ();
GdkColor bgcl;
	_gdk_color_from_rgb24 (&bgcl, RGB24(0,255,0));
PangoAttribute *attr
	= pango_attr_background_new (bgcl.red, bgcl.green,
	                             bgcl.blue);
	pango_attr_list_insert (list, attr);
	pango_layout_set_attributes (layout, list);
	pango_attr_list_unref (list);

	// GdkGC: text color
GdkColor fgcl;
	_gdk_color_from_rgb24 (&fgcl, MONO(0));
	gdk_gc_set_foreground (fgcl_gc, &fgcl);

	// gdk: drawing
gint y
	= max(m_->da_statusbar_height,
	      m_->statusbar_lf_height +edge_pitch * 2)
	-    (m_->statusbar_lf_height +edge_pitch);
	gdk_draw_layout (GDK_DRAWABLE(window),
	                 fgcl_gc,
	                 drawing_x +edge_pitch, y, layout);

	cairo_destroy (cr);
}

static gint _on_expose_statusbar (GtkWidget *statusbar,
                                  GdkEventExpose *event,
                                  gpointer data)
{
gtk2_windowing_s *m_ = &s_singlton;

	m_->is_gdk_exposed_statusbar = 1;
GdkGC *fgcl_gc
	= statusbar->style->text_gc[statusbar->state];
	_draw_memory_usage (event->window, fgcl_gc,
	                    m_->da_statusbar_layout,
	                    event->area.x,
	                    event->area.width);
	_draw_backlog_mode (event->window, fgcl_gc,
	                    m_->da_statusbar_layout,
	                    event->area.x,
	                    event->area.width);
	return FALSE; // CHECKED: TRUE also doesn't break event chain
}

// GDK_KEY_PRESS(8) GDK_KEY_RELEASE(9)
static gint _on_key (GtkWidget *app,
                     GdkEventKey *event,
                     gpointer data)
{
gtk2_windowing_s *m_ = &s_singlton;

	if (0xffff < event->keyval) {
unexpected(1 == 0)
		return FALSE;
	}
u16 keycode
	= (u16)event->keyval;

	// backlog mode support
u1 is_normal_mode
	= !(m_->is_backlog_mode) ? TRUE : FALSE;

	switch (event->type) {
	case GDK_KEY_PRESS:
		if (is_normal_mode)
			break;
		// backlog mode
//bool backlog_mode_continued =
		on_ptout->on_backlog_key_gdk2 (keycode, 1);
		return TRUE;
	case GDK_KEY_RELEASE:
		if (is_normal_mode)
			break;
		// backlog mode
bool backlog_mode_continued
		= on_ptout->on_backlog_key_gdk2 (keycode, 0);
		if (!backlog_mode_continued) {
			m_->is_backlog_mode = FALSE;
GdkWindow *window
			= GTK_WIDGET(m_->da_statusbar)->window;
			gdk_window_invalidate_rect (window, NULL, FALSE);
			return TRUE;
		}
		return TRUE;
	default:
unexpected(2 == 0)
		return FALSE;
	}

	// normal mode
	if (m_->on_key_gdk2) {
u1 is_keydown
		= (GDK_KEY_PRESS == event->type) ? 1 : 0;
bool keydown_and_vt100_convertable_and_write_succeeded
		= m_->on_key_gdk2 (keycode, is_keydown);
		if (keydown_and_vt100_convertable_and_write_succeeded)
			return TRUE;
	}
	return FALSE;
}

///////////////////////////////////////////////////////////////
// GTK event (UI frontend)

static void _on_quit_menu (gpointer data, guint action,
                            GtkWidget *menu_item)
{
unexpected(menu_item)

GtkWindow *app
	= _gtk_widget_get_root_window (menu_item);
	gtk_widget_destroy (GTK_WIDGET(app)); // causes GDK_DESTROY(1)
}

static void _on_edit_backlog (gpointer data, guint action,
                              GtkWidget *menu_item)
{
unexpected(menu_item)

gtk2_windowing_s *m_ = &s_singlton;
u1 still_worked
	= (m_->is_backlog_mode) ? TRUE : FALSE;
	if (still_worked)
		return;
	m_->is_backlog_mode = TRUE;
	gdk_window_invalidate_rect (GTK_WIDGET(m_->da_statusbar)->window,
	                            NULL, FALSE);
}

static const u8 FOURCC_AND_VERSION[8] = {
	'c', 'm', 'd', 'g',
	0x00, 0x01, 0x00, 0x00 // [0.1.0]-0 '26-11-XX to
};

static void _on_file_save (gpointer data, guint action,
                           GtkWidget *menu_item)
{
unexpected(menu_item)

gtk2_windowing_s *m_ = &s_singlton;
int fd = -1; u1 error_message_requested = TRUE;

	do {
u40 total = 0;
int flags
		= O_WRONLY/*|O_EXCL*/|O_CREAT|O_TRUNC;
		fd = open (m_->save_text_path, flags, 0644);
		if (-1 == fd)
			break;
		// (8) forcc+version
ssize_t written
		= write (fd, FOURCC_AND_VERSION,
		         usizeof(FOURCC_AND_VERSION));
		if (! (usizeof(FOURCC_AND_VERSION) == written))
			break;
		total += written;

u8 zero[8] = {0};
		// (N,align=8) text_backlog
u40 bytes;
		if (!text_backlog->save (fd, &bytes))
			break;
		if (0 < PADDING(8, bytes)) {
			written = write (fd, zero, PADDING(8, bytes));
			if (! (PADDING(8, bytes) == written))
				break;
		}
		total += ALIGN(8, bytes);

		// (N,align=8) frontend
unsigned cb
		= on_ptout->save_frontend (NULL);
void *frontend_archive
		= malloc (cb);
		on_ptout->save_frontend (frontend_archive);
		written = write (fd, frontend_archive, cb);
		free (frontend_archive);
		if (! (cb == written))
			break;
		if (0 < PADDING(8, cb)) {
			written = write (fd, zero, PADDING(8, cb));
			if (! (PADDING(8, cb) == written))
				break;
		}
		total += ALIGN(8, cb);

		error_message_requested = FALSE;
	} while (0);
	if (error_message_requested)
printf ("%s: !open()/write() @err=%d" "\n",
        m_->save_text_path, errno); // TODO: (*3)
	if (! (-1 == fd))
		close (fd);
	fd = -1, error_message_requested = TRUE;

	// image_backlog
	do {
u40 total = 0;
int flags
		= O_WRONLY/*|O_EXCL*/|O_CREAT|O_TRUNC;
		fd = open (m_->save_image_path, flags, 0644);
		if (-1 == fd)
			break;
		image_backlog->save (fd);
		error_message_requested = FALSE;
	} while (0);
	if (error_message_requested)
printf ("%s: !open()/write() @err=%d" "\n",
        m_->save_image_path, errno); // TODO: (*3)
	if (! (-1 == fd))
		close (fd);
	fd = -1, error_message_requested = TRUE;
}

///////////////////////////////////////////////////////////////
// interface


///////////////////////////////////////////////////////////////
// setup

static bool _create_gui_gtk2 (
  bool (*on_key_gdk2) (u16 keycode, u1 is_keydown)
, void (*on_gui_resized) (u12 da_width, u12 da_height)
, u12 ws_x, u12 ws_y
, u6 statusbar_height
, const char *save_path_prefix
)
{
gtk2_windowing_s *m_ = &s_singlton;

	// backlog porting path
caller_bug(save_path_prefix)
u1 has_waste_prefix
	= ('.' == save_path_prefix[0] &&
	   '/' == save_path_prefix[1]) ? TRUE : FALSE;
	if (has_waste_prefix)
		save_path_prefix += 2;
u1 is_full_path
	= ('/' == save_path_prefix[0]) ? TRUE : FALSE;
char *prefix
	= (is_full_path) ? strdup (save_path_prefix)
	                 : workdir->plus_dup (save_path_prefix);
unsigned prefix_len
	= ustrlen (prefix);
	if (NULL == m_->save_text_path) {
		m_->save_text_path = (char *)malloc (prefix_len +5 +1);
		strcpy (m_->save_text_path, prefix);
		strcat (m_->save_text_path, ".cmdg");
	}
	if (NULL == m_->save_image_path) {
		m_->save_image_path = (char *)malloc (prefix_len +5 +1);
		strcpy (m_->save_image_path, prefix);
		strcat (m_->save_image_path, ".ext2");
	}
	free (prefix);

	// GDK+ keyboard parsing
	m_->on_key_gdk2 = on_key_gdk2;

	// GTK+ windowing
GtkWidget *app;
	if (NULL == (app = gtk_window_new (GTK_WINDOW_TOPLEVEL)))
		return false;
	m_->app = GTK_WINDOW(app);
	gtk_window_set_policy (GTK_WINDOW(app), TRUE, TRUE, TRUE);
	g_signal_connect (app, "destroy",
	                  G_CALLBACK(_on_destroy), NULL);
	g_signal_connect (app, "key_press_event",
	                  G_CALLBACK(_on_key), NULL);
	g_signal_connect (app, "key_release_event",
	                  G_CALLBACK(_on_key), NULL);
	g_signal_connect (app, "configure_event",
	                  G_CALLBACK(_on_configure), NULL);

	// GtkWindow -> GtkBox(V)
GtkWidget *vbox
	= gtk_vbox_new (FALSE, 0);
	gtk_container_add (GTK_CONTAINER(app), vbox);
	// {

	//    GtkBox(V) (1/3) GtkMenuBar
GtkItemFactoryEntry menu_items[] = { {
	/* .path .accelerator .callback .callback_action .item_type
	   .extra_data */
	"/_File", NULL, NULL, 0, "<Branch>",
}, {
	"/File/Save", NULL, _on_file_save,
}, {
	"/File/Quit", "<CTRL>Q", _on_quit_menu, 0, "<StockItem>",
	GTK_STOCK_QUIT
}, {
	"/_Edit", NULL, NULL, 0, "<Branch>",
}, {
	"/_Edit/Back_log", NULL, _on_edit_backlog,
}, {
	"/_Options", NULL, NULL, 0, "<Branch>",
} };
GtkAccelGroup *accel_group
	= gtk_accel_group_new ();
GtkItemFactory *factory
	= gtk_item_factory_new (GTK_TYPE_MENU_BAR,
	                        "<Main>",
	                        accel_group);
	gtk_item_factory_create_items (factory,
	                               arraycountof(menu_items),
	                               menu_items,
	                               (void *)NULL);
GtkWidget *menubar
	= gtk_item_factory_get_widget (factory, "<Main>");
	gtk_box_pack_start (GTK_BOX(vbox), GTK_WIDGET(menubar),
	                    FALSE, FALSE, 0);
	gtk_widget_show (GTK_WIDGET(menubar));

	//    GtkBox(V) (2/3) GtkDrawingArea
GtkWidget *da
	= gtk_drawing_area_new ();
	g_signal_connect (da       , "expose_event",
	                  G_CALLBACK(_on_expose_da)       , NULL);
	gtk_box_pack_start (GTK_BOX(vbox), da, FALSE, FALSE, 0);
	gtk_widget_show (da);

	//    GtkBox(V) (3/3) GtkDrawingArea
GtkWidget *statusbar
	= gtk_drawing_area_new ();
	gtk_widget_set_size_request (statusbar, 1, statusbar_height);
	gtk_box_pack_end (GTK_BOX(vbox), statusbar, FALSE, FALSE, 0);
	gtk_widget_show (statusbar);

	// }
	gtk_widget_show (vbox);
	gtk_window_move (GTK_WINDOW(app), ws_x, ws_y);

	g_signal_connect (app      , "expose_event",
	                  G_CALLBACK(_on_expose_app)      , NULL);
	g_signal_connect (vbox     , "expose_event",
	                  G_CALLBACK(_on_expose_vbox)     , NULL);
	g_signal_connect (menubar  , "expose_event",
	                  G_CALLBACK(_on_expose_menubar)  , NULL);
	g_signal_connect (statusbar, "expose_event",
	                  G_CALLBACK(_on_expose_statusbar), NULL);

	gdk_threads_add_timeout (IDLE_INTERVAL_MS,
	                         _on_timer, (gpointer)da);
	_trans_timer_ctor (&m_->idle2showmem,
	                   IDLE_INTERVAL_MS, SHOWMEM_INTERVAL_MS);

	m_->vbox = GTK_VBOX(vbox);
	m_->da = GTK_DRAWING_AREA(da);
	m_->da_statusbar = GTK_DRAWING_AREA(statusbar);
	m_->da_statusbar_height = statusbar_height;
	m_->menubar = GTK_MENU_BAR(menubar);
	m_->on_gui_resized = on_gui_resized;
	return true;
}

///////////////////////////////////////////////////////////////
// interface (forwarder)

static GtkDrawingArea *_show_gui_gtk2 (u12 da_width, u12 da_height,
                                       u24 bgcl24,
                                       const char *statusbar_font_name)
{
gtk2_windowing_s *m_ = &s_singlton;

caller_bug(statusbar_font_name)
	gtk_widget_set_size_request (GTK_WIDGET(m_->da),
	                             da_width, da_height); // PENDING: (*4)
	gtk_widget_show_all (GTK_WIDGET(m_->app));
u24 menubar_bgcl24
	 = _gtk_menu_get_bgcl24 (GTK_WIDGET(m_->menubar));

GdkColor bgcl;
	_gdk_color_from_rgb24 (&bgcl, bgcl24);
	gtk_widget_modify_bg (GTK_WIDGET(m_->da), GTK_STATE_NORMAL, &bgcl);
FONT_SIZE font;
	m_->da_statusbar_layout =
	   gtk_widget_set_pango_font (GTK_WIDGET(m_->da_statusbar),
	                              statusbar_font_name, &font);
	m_->statusbar_lf_width = (u8)font.approximate_digit_width;
	m_->statusbar_lf_height = (u8)(max(font.height,
	                                   font.ascent + font.descent));
	m_->statusbar_bgcl24 = menubar_bgcl24;

	return m_->da;
}

static void _on_backend_changed (u12 da_x, u12 da_y,
                                 u12 da_width, u12 da_height)
{
gtk2_windowing_s *m_ = &s_singlton;

GdkWindow *window
	= GTK_WIDGET(m_->da)->window;
u12 da_x_end
	= gdk_window_get_width (window);
u12 da_y_end
	= gdk_window_get_height (window);
	if (0 < da_width)
		da_x_end = min(da_x +da_width, da_x_end);
	if (0 < da_height)
		da_y_end = min(da_y +da_height, da_y_end);
GdkRectangle r = {
	.x = da_x, .y = da_y,
	.width = da_x_end -da_x, .height = da_y_end -da_y };
	gdk_window_invalidate_rect (window, &r, FALSE);
}

///////////////////////////////////////////////////////////////
// readability sugar

static const READABILITY_SUGAR_GTK2_WINDOWING _gtk2_windowing = {
	.create_gui = _create_gui_gtk2,
	.show_gui = _show_gui_gtk2,
	.on_backend_changed = _on_backend_changed,
};
const READABILITY_SUGAR_GTK2_WINDOWING *gtk2_windowing = &_gtk2_windowing;

///////////////////////////////////////////////////////////////
// footnote

/* NOTE: (*1)
   Only gtk_widget_get_window() + gdk_window_get_[width|height]()
   returns right size of GtkVBox.

   NG#1: gtk_widget_get_requisition()
   -> returns booted size that ignores all resizing that the
      user gives on GUI.
   NG#2: gtk_widget_get_size_request()
   -> always returns -1x-1 (unknown behavior)

   However, now non-client area (= title-bar and frame-edge
   excluded area) of app(GtkWindow) equals to size of GtkVBox,
   therefore it feels like getting same result even if functions
   are called to GtkWindow not to GtkVBox.

   ATTENTION: (*2)
   This calling gives statusbar(GtkDrawingArea) able to follow
   the resizing with frame-window(GtkWindow) automatically,
   with fitting the bottom.
   I don't know why it gets able to work.

	TODO: (*3)
	It should prepare error log subsystem and collaborate with
	status bar.

   PENDING: (*4)
   gtk_widget_set_size_request() calling to GtkWindow at this
   timing must be given the hight of GtkMenuBar.
  (That's why we can't get GtkMenuBar's running height before
   GDK_EXPOSE event getting available.)
   This isn't supposed to be, so gtk_widget_set_size_request()
   is called to GtkDrawingArea not to GtkWindow.
 */
