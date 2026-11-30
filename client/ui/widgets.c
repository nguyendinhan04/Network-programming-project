// =============================================================================
// File   : client/ui/widgets.c
// Purpose: Immediate-mode controls used by the three screens.
// =============================================================================

#include "widgets.h"
#include <stdio.h>
#include <string.h>

void ui_panel(Rectangle r) {
    DrawRectangleRec(r, UI_PANEL);
    DrawRectangleLinesEx(r, 1, UI_LINE);
}

void ui_text(int x, int y, int size, Color color, const char *text) {
    if (text) DrawText(text, x, y, size, color);
}

void ui_text_centered(int center_x, int y, int size, Color color, const char *text) {
    if (!text) return;
    int w = MeasureText(text, size);
    DrawText(text, center_x - w / 2, y, size, color);
}

bool ui_button(Rectangle r, const char *label, bool enabled, bool selected) {
    Vector2 mouse = GetMousePosition();
    bool hover = enabled && CheckCollisionPointRec(mouse, r);
    Color fill = UI_BUTTON;
    if (!enabled) fill = UI_BG;
    else if (hover || selected) fill = UI_BUTTON_HOVER;

    DrawRectangleRec(r, fill);
    DrawRectangleLinesEx(r, 1, (hover || selected) ? UI_ACCENT : UI_LINE);

    int size = 18;
    const char *shown = label ? label : "";
    int w = MeasureText(shown, size);
    Color fg = enabled ? UI_TEXT : UI_MUTED;
    DrawText(shown,
             (int)(r.x + (r.width - w) / 2),
             (int)(r.y + (r.height - size) / 2),
             size, fg);

    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

void ui_textbox(Rectangle r, char *buf, int cap, bool enabled, bool focused,
                bool secret, const char *placeholder) {
    if (!buf || cap <= 1) return;

    DrawRectangleRec(r, UI_BG);
    DrawRectangleLinesEx(r, 1, enabled && focused ? UI_ACCENT : UI_LINE);

    if (enabled && focused) {
        int key = GetCharPressed();
        while (key > 0) {
            if (key >= 32 && key <= 126 && (int)strlen(buf) < cap - 1) {
                int n = (int)strlen(buf);
                buf[n] = (char)key;
                buf[n + 1] = '\0';
            }
            key = GetCharPressed();
        }
        if (IsKeyPressed(KEY_BACKSPACE)) {
            int n = (int)strlen(buf);
            if (n > 0) buf[n - 1] = '\0';
        }
    }

    char shown[128];
    shown[0] = '\0';
    if (buf[0] == '\0' && (!enabled || !focused) && placeholder) {
        ui_text((int)r.x + 10, (int)r.y + 9, 18, UI_MUTED, placeholder);
        return;
    }

    if (secret) {
        int n = (int)strlen(buf);
        if (n > (int)sizeof(shown) - 1) n = (int)sizeof(shown) - 1;
        memset(shown, '*', (size_t)n);
        shown[n] = '\0';
    } else {
        snprintf(shown, sizeof(shown), "%s", buf);
    }

    ui_text((int)r.x + 10, (int)r.y + 9, 18, UI_TEXT, shown);
    if (enabled && focused && ((int)(GetTime() * 2) % 2) == 0) {
        int w = MeasureText(shown, 18);
        DrawRectangle((int)r.x + 12 + w, (int)r.y + 8, 2, 20, UI_TEXT);
    }
}
