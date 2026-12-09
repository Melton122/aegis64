#ifndef AEGIS64_VIDEO_GUI_H
#define AEGIS64_VIDEO_GUI_H

#include <kernel/types.h>

#define GUI_MAX_WINDOWS 32
#define GUI_MAX_WIDGETS 128
#define GUI_MAX_EVENTS  64
#define GUI_MAX_MENU_ITEMS 16

/* Widget types */
#define GUI_WIDGET_WINDOW   0
#define GUI_WIDGET_BUTTON   1
#define GUI_WIDGET_LABEL    2
#define GUI_WIDGET_TEXTBOX  3
#define GUI_WIDGET_MENU     4
#define GUI_WIDGET_PANEL    5

/* Event types */
#define GUI_EVENT_NONE      0
#define GUI_EVENT_MOUSE_MOVE 1
#define GUI_EVENT_MOUSE_DOWN 2
#define GUI_EVENT_MOUSE_UP   3
#define GUI_EVENT_KEY_DOWN   4
#define GUI_EVENT_KEY_UP     5
#define GUI_EVENT_CLICK      6
#define GUI_EVENT_CLOSE      7
#define GUI_EVENT_RESIZE     8

struct gui_event {
    int type;
    int x, y;
    int button;
    int key;
    void *widget;
    void *window;
};

/* Theme colors */
struct gui_theme {
    uint32_t bg_color;
    uint32_t fg_color;
    uint32_t title_bg;
    uint32_t title_fg;
    uint32_t button_bg;
    uint32_t button_fg;
    uint32_t button_hover;
    uint32_t textbox_bg;
    uint32_t textbox_fg;
    uint32_t textbox_cursor;
    uint32_t border_color;
    uint32_t menu_bg;
    uint32_t menu_fg;
    uint32_t menu_highlight;
};

struct gui_widget {
    int type;
    int x, y, w, h;
    char text[128];
    int visible;
    int focused;
    int hovered;
    uint32_t bg_color;
    uint32_t fg_color;
    void *data;  /* widget-specific data */
    void (*on_click)(struct gui_widget *w);
    void (*on_change)(struct gui_widget *w);
    struct gui_widget *next;
};

struct gui_window {
    int id;
    int x, y, w, h;
    char title[128];
    int visible;
    int focused;
    int dragging;
    int drag_x, drag_y;
    struct gui_widget *widgets;
    struct gui_window *next;
};

void gui_init(void);
void gui_render(void);
void gui_handle_event(struct gui_event *event);

/* Window management */
struct gui_window *gui_create_window(const char *title, int x, int y, int w, int h);
void gui_destroy_window(struct gui_window *win);
void gui_show_window(struct gui_window *win);
void gui_hide_window(struct gui_window *win);
void gui_move_window(struct gui_window *win, int x, int y);

/* Widget creation */
struct gui_widget *gui_create_button(struct gui_window *win, const char *text, int x, int y, int w, int h);
struct gui_widget *gui_create_label(struct gui_window *win, const char *text, int x, int y);
struct gui_widget *gui_create_textbox(struct gui_window *win, int x, int y, int w, int h);
struct gui_widget *gui_create_menu(struct gui_window *win, int x, int y);

/* Menu management */
void gui_menu_add_item(struct gui_widget *menu, const char *label, void (*callback)(void));

/* Theme */
void gui_set_theme(struct gui_theme *theme);
struct gui_theme *gui_get_theme(void);

/* Default themes */
extern struct gui_theme gui_theme_dark;
extern struct gui_theme gui_theme_light;

#endif
