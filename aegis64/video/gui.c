#include <video/gui.h>
#include <video/fb.h>
#include <video/gfx.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>

static struct gui_window *window_list = NULL;
static struct gui_widget widget_pool[GUI_MAX_WIDGETS];
static int widget_count = 0;
static struct gui_event event_queue[GUI_MAX_EVENTS];
static int event_head = 0, event_tail = 0;
static struct gui_theme current_theme;
static struct gui_window *focused_window = NULL;

/* Default dark theme */
struct gui_theme gui_theme_dark = {
    .bg_color      = 0xFF1E1E2E,
    .fg_color      = 0xFFCDD6F4,
    .title_bg      = 0xFF313244,
    .title_fg      = 0xFFCDD6F4,
    .button_bg     = 0xFF45475A,
    .button_fg     = 0xFFCDD6F4,
    .button_hover  = 0xFF585B70,
    .textbox_bg    = 0xFF181825,
    .textbox_fg    = 0xFFCDD6F4,
    .textbox_cursor= 0xFFF5E0DC,
    .border_color  = 0xFF585B70,
    .menu_bg       = 0xFF313244,
    .menu_fg       = 0xFFCDD6F4,
    .menu_highlight= 0xFF45475A,
};

/* Default light theme */
struct gui_theme gui_theme_light = {
    .bg_color      = 0xFFEFF1F5,
    .fg_color      = 0xFF4C4F69,
    .title_bg      = 0xFFDCE0E8,
    .title_fg      = 0xFF4C4F69,
    .button_bg     = 0xFFCCD0DA,
    .button_fg     = 0xFF4C4F69,
    .button_hover  = 0xFFBCC0CC,
    .textbox_bg    = 0xFFFFFFFF,
    .textbox_fg    = 0xFF4C4F69,
    .textbox_cursor= 0xFFDC8A78,
    .border_color  = 0xFFBCC0CC,
    .menu_bg       = 0xFFDCE0E8,
    .menu_fg       = 0xFF4C4F69,
    .menu_highlight= 0xFFCCD0DA,
};

void gui_init(void)
{
    memset(widget_pool, 0, sizeof(widget_pool));
    widget_count = 0;
    current_theme = gui_theme_dark;
    printk("gui: toolkit initialized (dark theme)\n");
}

void gui_set_theme(struct gui_theme *theme)
{
    current_theme = *theme;
}

struct gui_theme *gui_get_theme(void)
{
    return &current_theme;
}

static struct gui_widget *alloc_widget(void)
{
    if (widget_count >= GUI_MAX_WIDGETS) return NULL;
    return &widget_pool[widget_count++];
}

/* Window management */
struct gui_window *gui_create_window(const char *title, int x, int y, int w, int h)
{
    struct gui_window *win = kmalloc(sizeof(struct gui_window));
    if (!win) return NULL;

    memset(win, 0, sizeof(*win));
    win->id = widget_count;
    win->x = x; win->y = y;
    win->w = w; win->h = h;
    strncpy(win->title, title, sizeof(win->title) - 1);
    win->visible = 1;
    win->widgets = NULL;

    /* Add to list */
    win->next = window_list;
    window_list = win;

    printk("gui: window '%s' created at (%d,%d) %dx%d\n", title, x, y, w, h);
    return win;
}

void gui_destroy_window(struct gui_window *win)
{
    if (!win) return;

    struct gui_window **pp = &window_list;
    while (*pp) {
        if (*pp == win) {
            *pp = win->next;
            break;
        }
        pp = &(*pp)->next;
    }

    kfree(win);
}

void gui_show_window(struct gui_window *win) { if (win) win->visible = 1; }
void gui_hide_window(struct gui_window *win) { if (win) win->visible = 0; }
void gui_move_window(struct gui_window *win, int x, int y) { if (win) { win->x = x; win->y = y; } }

/* Widget creation */
struct gui_widget *gui_create_button(struct gui_window *win, const char *text, int x, int y, int w, int h)
{
    struct gui_widget *wgt = alloc_widget();
    if (!wgt) return NULL;

    wgt->type = GUI_WIDGET_BUTTON;
    wgt->x = x; wgt->y = y;
    wgt->w = w; wgt->h = h;
    strncpy(wgt->text, text, sizeof(wgt->text) - 1);
    wgt->visible = 1;
    wgt->bg_color = current_theme.button_bg;
    wgt->fg_color = current_theme.button_fg;

    /* Add to window's widget list */
    wgt->next = win->widgets;
    win->widgets = wgt;

    return wgt;
}

struct gui_widget *gui_create_label(struct gui_window *win, const char *text, int x, int y)
{
    struct gui_widget *wgt = alloc_widget();
    if (!wgt) return NULL;

    wgt->type = GUI_WIDGET_LABEL;
    wgt->x = x; wgt->y = y;
    wgt->w = strlen(text) * 8;
    wgt->h = 12;
    strncpy(wgt->text, text, sizeof(wgt->text) - 1);
    wgt->visible = 1;
    wgt->bg_color = current_theme.bg_color;
    wgt->fg_color = current_theme.fg_color;

    wgt->next = win->widgets;
    win->widgets = wgt;

    return wgt;
}

struct gui_widget *gui_create_textbox(struct gui_window *win, int x, int y, int w, int h)
{
    struct gui_widget *wgt = alloc_widget();
    if (!wgt) return NULL;

    wgt->type = GUI_WIDGET_TEXTBOX;
    wgt->x = x; wgt->y = y;
    wgt->w = w; wgt->h = h;
    wgt->visible = 1;
    wgt->bg_color = current_theme.textbox_bg;
    wgt->fg_color = current_theme.textbox_fg;

    wgt->next = win->widgets;
    win->widgets = wgt;

    return wgt;
}

struct gui_widget *gui_create_menu(struct gui_window *win, int x, int y)
{
    struct gui_widget *wgt = alloc_widget();
    if (!wgt) return NULL;

    wgt->type = GUI_WIDGET_MENU;
    wgt->x = x; wgt->y = y;
    wgt->w = 150;
    wgt->h = 0;
    wgt->visible = 1;
    wgt->bg_color = current_theme.menu_bg;
    wgt->fg_color = current_theme.menu_fg;

    wgt->next = win->widgets;
    win->widgets = wgt;

    return wgt;
}

void gui_menu_add_item(struct gui_widget *menu, const char *label, void (*callback)(void))
{
    if (menu->type != GUI_WIDGET_MENU) return;
    /* Simplified: just track item count */
    menu->h += 24;
    (void)label; (void)callback;
}

/* Event handling */
static void push_event(struct gui_event *event)
{
    int next = (event_head + 1) % GUI_MAX_EVENTS;
    if (next == event_tail) return; /* Full */
    event_queue[event_head] = *event;
    event_head = next;
}

void gui_handle_event(struct gui_event *event)
{
    if (!event) return;

    struct gui_window *win;
    struct gui_widget *wgt;

    switch (event->type) {
    case GUI_EVENT_MOUSE_DOWN:
        /* Find which window was clicked */
        for (win = window_list; win; win = win->next) {
            if (!win->visible) continue;
            if (event->x >= win->x && event->x < win->x + win->w &&
                event->y >= win->y && event->y < win->y + win->h) {

                /* Check title bar for drag */
                if (event->y < win->y + 20) {
                    win->dragging = 1;
                    win->drag_x = event->x - win->x;
                    win->drag_y = event->y - win->y;
                    focused_window = win;
                }

                /* Check widgets */
                for (wgt = win->widgets; wgt; wgt = wgt->next) {
                    if (!wgt->visible) continue;
                    int wx = win->x + wgt->x;
                    int wy = win->y + 20 + wgt->y;
                    if (event->x >= wx && event->x < wx + wgt->w &&
                        event->y >= wy && event->y < wy + wgt->h) {
                        wgt->focused = 1;
                        if (wgt->on_click) wgt->on_click(wgt);
                    }
                }
                break;
            }
        }
        break;

    case GUI_EVENT_MOUSE_UP:
        for (win = window_list; win; win = win->next)
            win->dragging = 0;
        break;

    case GUI_EVENT_MOUSE_MOVE:
        /* Update hover states */
        for (win = window_list; win; win = win->next) {
            if (win->dragging) {
                win->x = event->x - win->drag_x;
                win->y = event->y - win->drag_y;
            }

            for (wgt = win->widgets; wgt; wgt = wgt->next) {
                int wx = win->x + wgt->x;
                int wy = win->y + 20 + wgt->y;
                wgt->hovered = (event->x >= wx && event->x < wx + wgt->w &&
                               event->y >= wy && event->y < wy + wgt->h);
            }
        }
        break;

    default:
        break;
    }
}

/* Rendering */
static void render_widget(struct gui_widget *wgt, int offx, int offy)
{
    if (!wgt->visible) return;

    int x = offx + wgt->x;
    int y = offy + wgt->y;

    switch (wgt->type) {
    case GUI_WIDGET_BUTTON:
        gfx_draw_rect(x, y, wgt->w, wgt->h,
                         wgt->hovered ? current_theme.button_hover : wgt->bg_color);
        /* Draw border */
        gfx_draw_rect(x, y, wgt->w, 1, current_theme.border_color);
        gfx_draw_rect(x, y + wgt->h - 1, wgt->w, 1, current_theme.border_color);
        gfx_draw_rect(x, y, 1, wgt->h, current_theme.border_color);
        gfx_draw_rect(x + wgt->w - 1, y, 1, wgt->h, current_theme.border_color);
        /* Draw text centered */
        {
            int tw = strlen(wgt->text) * 8;
            int tx = x + (wgt->w - tw) / 2;
            int ty = y + (wgt->h - 8) / 2;
            gfx_draw_string(tx, ty, wgt->text, wgt->fg_color);
        }
        break;

    case GUI_WIDGET_LABEL:
        gfx_draw_string(x, y, wgt->text, wgt->fg_color);
        break;

    case GUI_WIDGET_TEXTBOX:
        gfx_draw_rect(x, y, wgt->w, wgt->h, wgt->bg_color);
        /* Draw border */
        gfx_draw_rect(x, y, wgt->w, 1, current_theme.border_color);
        gfx_draw_rect(x, y + wgt->h - 1, wgt->w, 1, current_theme.border_color);
        gfx_draw_rect(x, y, 1, wgt->h, current_theme.border_color);
        gfx_draw_rect(x + wgt->w - 1, y, 1, wgt->h, current_theme.border_color);
        /* Draw cursor if focused */
        if (wgt->focused) {
            int cx = x + 4 + strlen(wgt->text) * 8;
            gfx_draw_rect(cx, y + 2, 2, wgt->h - 4, current_theme.textbox_cursor);
        }
        /* Draw text */
        gfx_draw_string(x + 4, y + (wgt->h - 8) / 2, wgt->text, wgt->fg_color);
        break;

    case GUI_WIDGET_MENU:
        gfx_draw_rect(x, y, wgt->w, wgt->h, wgt->bg_color);
        gfx_draw_rect(x, y, wgt->w, 1, current_theme.border_color);
        gfx_draw_rect(x, y + wgt->h - 1, wgt->w, 1, current_theme.border_color);
        break;
    }
}

static void render_window(struct gui_window *win)
{
    if (!win->visible) return;

    /* Draw window body */
    gfx_draw_rect(win->x, win->y, win->w, win->h, current_theme.bg_color);

    /* Draw title bar */
    gfx_draw_rect(win->x, win->y, win->w, 20,
                     win->focused ? current_theme.title_bg : current_theme.border_color);
    gfx_draw_string(win->x + 6, win->y + 6, win->title, current_theme.title_fg);

    /* Draw close button */
    gfx_draw_rect(win->x + win->w - 18, win->y + 2, 16, 16, 0xFFCC3333);
    gfx_draw_string(win->x + win->w - 14, win->y + 4, "X", 0xFFFFFFFF);

    /* Draw border */
    gfx_draw_rect(win->x, win->y, win->w, 1, current_theme.border_color);
    gfx_draw_rect(win->x, win->y + win->h - 1, win->w, 1, current_theme.border_color);
    gfx_draw_rect(win->x, win->y, 1, win->h, current_theme.border_color);
    gfx_draw_rect(win->x + win->w - 1, win->y, 1, win->h, current_theme.border_color);

    /* Render widgets */
    struct gui_widget *wgt;
    for (wgt = win->widgets; wgt; wgt = wgt->next) {
        render_widget(wgt, win->x, win->y + 20);
    }
}

void gui_render(void)
{
    /* Render all windows back-to-front */
    struct gui_window *win;
    for (win = window_list; win; win = win->next) {
        render_window(win);
    }
}
