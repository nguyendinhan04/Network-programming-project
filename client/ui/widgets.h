// =============================================================================
// File   : client/ui/widgets.h
// Purpose: Flat rectangles, one font, no textures. ASCII only: the default
//          Raylib font has no Vietnamese glyphs.
// =============================================================================

#ifndef UI_WIDGETS_H
#define UI_WIDGETS_H

#include "raylib.h"

#define UI_WIDTH   1280
#define UI_HEIGHT  720

#define UI_BG            ((Color){ 30, 34, 40, 255 })
#define UI_PANEL         ((Color){ 44, 49, 58, 255 })
#define UI_BUTTON        ((Color){ 58, 66, 78, 255 })
#define UI_BUTTON_HOVER  ((Color){ 78, 98, 118, 255 })
#define UI_LINE          ((Color){ 96, 104, 116, 255 })
#define UI_TEXT          ((Color){ 236, 239, 244, 255 })
#define UI_MUTED         ((Color){ 168, 176, 188, 255 })
#define UI_ACCENT        ((Color){ 129, 161, 193, 255 })
#define UI_OK            ((Color){ 163, 190, 140, 255 })
#define UI_WARN          ((Color){ 214, 176, 104, 255 })
#define UI_BAD           ((Color){ 191, 97, 106, 255 })
#define UI_INK           ((Color){ 30, 34, 40, 255 })

void ui_panel(Rectangle r);
void ui_text(int x, int y, int size, Color color, const char *text);
void ui_text_centered(int center_x, int y, int size, Color color, const char *text);

/* `selected` draws an accent border. Disabled buttons ignore clicks. */
bool ui_button(Rectangle r, const char *label, bool enabled, bool selected);

void ui_textbox(Rectangle r, char *buf, int cap, bool enabled, bool focused,
                bool secret, const char *placeholder);

#endif /* UI_WIDGETS_H */
