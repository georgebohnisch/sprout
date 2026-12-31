/* Private interfaces for the three Window Manager modules. */
#ifndef SPROUT_UI_H
#define SPROUT_UI_H
#include "windows.h"

enum { geneva = 3, monaco = 4 };
extern RGBColor black, white, platinum, shade, darkGray, green, red, blue;
void ui_font(int id, int size, int style);
void ui_text(int x, int y, const char *s);
int ui_width_of(const char *s);
void ui_right_text(int x, int y, const char *s);
void ui_rule(int left, int right, int y);
void ui_paint_rect(Rect r, RGBColor *bg);
StringPtr ui_pascal_text(const char *s, Str255 buf);
void ui_title(ControlHandle button, const char *s);
void ui_make_url(char *dest, size_t size, const Options *config, const char *ip);
bool ui_copy_text(Ptr bytes, long size);

void show_notice(bool clear);
void invalidate_about(void);
void refresh_menus(void);

extern WindowPtr preferences;
bool open_preferences(void);
void close_preferences(void);
void show_preferences(bool open);
bool preferences_open(void);
void show_updates(bool check);
void prefs_idle(void);
void prefs_update(void);
void prefs_stopped(const char *ip);
void prefs_deactivate(void);
void prefs_draw(void);
bool prefs_can_paste(void);
bool prefs_can_select(void);
void prefs_edit(int item);
bool prefs_shortcut(unsigned key);
void pref_key(unsigned key);
void prefs_mouse(Point where);

extern WindowPtr logWindow, inspector;
bool open_log_windows(WindowPtr status);
void close_log_windows(void);
bool log_open(void);
void log_show(bool open);
void log_clear(void);
void log_refresh(void);
void log_draw(WindowPtr w);
void grow_log(Point where);
void log_mouse(WindowPtr w, Point where);
void log_key(WindowPtr w, unsigned key);
void close_detail(void);
void detail_activate(bool active);
bool detail_has_text(void);
void detail_edit(int item);
#endif
