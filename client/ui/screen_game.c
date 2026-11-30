// =============================================================================
// File   : client/ui/screen_game.c
// Purpose: Match board. Mine, shop, and resource actions are sent.
//          Castle equip and attack stay local until TV4 defines them.
// =============================================================================

#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

enum {
    BAR_H = 64,
    CELL_W = 250,
    CELL_H = 150,
    CELL_GAP = 14
};

static int g_shop;
static int g_ranks;
static int g_picked;          /* 0 none, 1..6 mine, 7..9 castle */
static int g_resource = -1;   /* -1 none, 0 wood, 1 stone, 2 iron */
static int g_question_open;   /* 1 while the current site is showing choices */

typedef struct {
    const char *id;
    const char *label;
    const char *cost;
    int         stock_index;
} ShopRow;

/* Display copy of the prices in API.md. The server remains the authority.
   These strings are not sent. */
static const ShopRow SHOP[] = {
    { "fence",       "Fence",       "200 wood, 50 stone",              ITEM_FENCE },
    { "wood_wall",   "Wood wall",   "1000 wood, 100 stone, 100 iron",  ITEM_WOOD_WALL },
    { "stone_wall",  "Stone wall",  "200 wood, 1000 stone, 200 iron",  ITEM_STONE_WALL },
    { "legend_wall", "Legend wall", "1000 wood, 2000 stone, 1000 iron", ITEM_LEGEND_WALL },
    { "ballista",    "Ballista",    "1500 wood, 200 iron",             ITEM_BALLISTA },
    { "catapult",    "Catapult",    "400 wood, 1500 stone, 300 iron",  ITEM_CATAPULT },
    { "cannon",      "Cannon",      "500 wood, 2500 stone, 1800 iron", ITEM_CANNON },
};

void screen_game_reset(void) {
    g_shop = 0;
    g_ranks = 0;
    g_picked = 0;
    g_resource = -1;
    g_question_open = 0;
}

static int grid_x(void) {
    int grid_w = 3 * CELL_W + 2 * CELL_GAP;
    return (UI_WIDTH - grid_w) / 2;
}

static bool draw_cell(Rectangle r, bool enabled, Color bar,
                      const char *title, const char *line2, const char *line3) {
    Vector2 mouse = GetMousePosition();
    bool hover = enabled && CheckCollisionPointRec(mouse, r);
    DrawRectangleRec(r, hover ? UI_BUTTON_HOVER : UI_PANEL);
    DrawRectangleLinesEx(r, 1, hover ? UI_ACCENT : UI_LINE);
    DrawRectangle((int)r.x, (int)r.y, 6, (int)r.height, bar);
    ui_text((int)r.x + 16, (int)r.y + 16, 22, UI_TEXT, title);
    ui_text((int)r.x + 16, (int)r.y + 52, 18, UI_MUTED, line2 ? line2 : "");
    if (line3 && line3[0]) {
        ui_text((int)r.x + 16, (int)r.y + 80, 16, UI_MUTED, line3);
    }
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void res_pair(int x, int y, const char *name, int known, int value,
                     int delta_known, int delta) {
    char buf[16];
    ui_text(x, y, 14, UI_MUTED, name);
    if (!known) snprintf(buf, sizeof(buf), "--");
    else snprintf(buf, sizeof(buf), "%d", value);
    ui_text(x, y + 16, 20, UI_TEXT, buf);
    if (known && delta_known && delta != 0) {
        snprintf(buf, sizeof(buf), "%+d", delta);
        ui_text(x + 40, y + 20, 14, UI_OK, buf);
    }
}

static int can_send(const ClientView *view) {
    return view->logged_in && view->link_up && view->pending[0] == '\0';
}

static int cmp_standings(const StandingRow *a, const StandingRow *b) {
    if (a->gold != b->gold) return (a->gold > b->gold) ? 1 : -1;
    if (a->iron != b->iron) return (a->iron > b->iron) ? 1 : -1;
    if (a->stone != b->stone) return (a->stone > b->stone) ? 1 : -1;
    if (a->wood != b->wood) return (a->wood > b->wood) ? 1 : -1;
    return 0;
}

static void sort_standings(StandingRow *rows, int n) {
    for (int i = 1; i < n; i++) {
        StandingRow key = rows[i];
        int j = i - 1;
        while (j >= 0 && cmp_standings(&rows[j], &key) < 0) {
            rows[j + 1] = rows[j];
            j--;
        }
        rows[j + 1] = key;
    }
}

static void draw_shop(const ClientView *view) {
    Rectangle panel = { 200, 88, 880, 560 };
    ui_panel(panel);
    ui_text(220, 104, 24, UI_TEXT, "Shop");
    ui_text(220, 140, 16, UI_MUTED, "The server checks the price. Buy sends the item name.");
    ui_text(220, 168, 16, UI_MUTED, "Item");
    ui_text(420, 168, 16, UI_MUTED, "Cost");
    ui_text(820, 168, 16, UI_MUTED, "Owned");

    if (ui_button((Rectangle){ 960, 100, 100, 32 }, "Close", true, false)) {
        g_shop = 0;
    }

    int send = can_send(view);
    for (int i = 0; i < (int)(sizeof(SHOP) / sizeof(SHOP[0])); i++) {
        float y = 196 + i * 56;
        char owned[16];
        ui_text(220, (int)y + 8, 18, UI_TEXT, SHOP[i].label);
        ui_text(420, (int)y + 8, 16, UI_MUTED, SHOP[i].cost);
        if (!view->stock_known) snprintf(owned, sizeof(owned), "--");
        else snprintf(owned, sizeof(owned), "%d", view->stock[SHOP[i].stock_index]);
        ui_text(820, (int)y + 8, 18, UI_TEXT, owned);
        if (ui_button((Rectangle){ 900, y, 100, 32 }, "Buy", send, false)) {
            ui_buy_item(SHOP[i].id);
        }
    }
}

static void draw_rank_rows(const ClientView *view, int final_order) {
    ui_text(300, 216, 16, UI_MUTED, "Rank");
    ui_text(370, 216, 16, UI_MUTED, "Team");
    ui_text(560, 216, 16, UI_MUTED, "Gold");
    ui_text(640, 216, 16, UI_MUTED, "Iron");
    ui_text(720, 216, 16, UI_MUTED, "Stone");
    ui_text(820, 216, 16, UI_MUTED, "Wood");

    if (!view->standings_known) {
        ui_text(300, 260, 18, UI_TEXT, "No standings yet.");
        return;
    }
    if (view->standing_count <= 0) {
        ui_text(300, 260, 18, UI_TEXT, "No teams in the match.");
        return;
    }

    int n = view->standing_count;
    if (n > MAX_TEAMS) n = MAX_TEAMS;
    StandingRow rows[MAX_TEAMS];
    memcpy(rows, view->standings, (size_t)n * sizeof(StandingRow));
    if (!final_order) sort_standings(rows, n);

    int rank = 1;
    for (int i = 0; i < n; i++) {
        if (!final_order) {
            if (i > 0 && cmp_standings(&rows[i], &rows[i - 1]) != 0) rank = i + 1;
        } else {
            rank = rows[i].rank > 0 ? rows[i].rank : i + 1;
        }
        Color fg = (view->my_team_id >= 0 && rows[i].team_id == view->my_team_id)
                       ? UI_ACCENT : UI_TEXT;
        char col[32];
        int y = 248 + i * 28;
        snprintf(col, sizeof(col), "%d", rank);
        ui_text(300, y, 18, fg, col);
        ui_text(370, y, 18, fg, rows[i].team_name[0] ? rows[i].team_name : "(unnamed)");
        snprintf(col, sizeof(col), "%d", rows[i].gold);
        ui_text(560, y, 18, fg, col);
        snprintf(col, sizeof(col), "%d", rows[i].iron);
        ui_text(640, y, 18, fg, col);
        snprintf(col, sizeof(col), "%d", rows[i].stone);
        ui_text(720, y, 18, fg, col);
        snprintf(col, sizeof(col), "%d", rows[i].wood);
        ui_text(820, y, 18, fg, col);
    }
}

static void draw_ranks(const ClientView *view) {
    Rectangle panel = { 280, 100, 720, 500 };
    ui_panel(panel);
    ui_text(300, 116, 24, UI_TEXT, "Standings");
    ui_text(300, 152, 16, UI_MUTED, "Order: gold, iron, stone, wood. Ties share a rank.");

    if (ui_button((Rectangle){ 860, 112, 100, 32 }, "Close", true, false)) {
        g_ranks = 0;
    }
    draw_rank_rows(view, 0);
}

static void draw_final(const ClientView *view) {
    Rectangle panel = { 280, 100, 720, 500 };
    ui_panel(panel);
    ui_text(300, 116, 24, UI_TEXT, "Final standings");
    ui_text(300, 152, 16, UI_MUTED, "Order: gold, iron, stone, wood. Ties share a rank.");
    if (ui_button((Rectangle){ 760, 112, 200, 32 }, "Back to lobby", true, false)) {
        view_finish_to_lobby();
    }
    draw_rank_rows(view, 1);
}

static const char *resource_name(int id) {
    if (id == 0) return "wood";
    if (id == 1) return "stone";
    if (id == 2) return "iron";
    return "";
}

static void draw_wrapped(int x, int y, int width, int size, Color color,
                         const char *text);

static void draw_elapsed(const ClientView *view) {
    char buf[40];
    long elapsed = -1;
    if (view->match_clock_known && view->match_start > 0) {
        if (view->match_elapsed_frozen) elapsed = view->match_elapsed_sec;
        else elapsed = (long)(time(NULL) - view->match_start);
        if (elapsed < 0) elapsed = 0;
    }
    if (elapsed < 0) {
        snprintf(buf, sizeof(buf), "--:--:--");
    } else {
        snprintf(buf, sizeof(buf), "%02ld:%02ld:%02ld",
                 elapsed / 3600, (elapsed % 3600) / 60, elapsed % 60);
    }
    ui_text(248, 22, 18, UI_TEXT, buf);
}

static void draw_mine_detail(const ClientView *view) {
    int site = g_picked;
    int show_question = view->question_known && view->question_site == site;
    int send = can_send(view);
    if (show_question) {
        g_question_open = 1;
    } else if (g_question_open) {
        g_question_open = 0;
        g_resource = -1;
    }
    Rectangle panel = { 280, 96, 720, 520 };
    char title[32];
    snprintf(title, sizeof(title), "Mine %d", site);
    ui_panel(panel);
    ui_text(300, 112, 24, UI_TEXT, title);

    if (ui_button((Rectangle){ 860, 108, 100, 32 }, "Close", true, false)) {
        g_picked = 0;
        g_resource = -1;
        return;
    }

    const char *names[] = { "Wood", "Stone", "Iron" };
    for (int i = 0; i < 3; i++) {
        if (ui_button((Rectangle){ 300 + i * 140, 156, 124, 36 },
                      names[i], send, g_resource == i)) {
            g_resource = i;
        }
    }

    if (ui_button((Rectangle){ 740, 156, 200, 36 }, "Ask question", send, false)) {
        if (g_resource < 0) {
            view_set_toast("Select wood, stone, or iron first.", TOAST_INFO);
        } else {
            ui_get_question(site, resource_name(g_resource));
        }
    }

    if (!show_question) {
        ui_text(300, 220, 16, UI_MUTED, "Ask a question to load the prompt and choices.");
        return;
    }

    draw_wrapped(300, 214, 680, 18, UI_TEXT, view->question_prompt);
    for (int i = 0; i < view->question_count && i < 4; i++) {
        const char *label = view->question_choices[i][0]
                                ? view->question_choices[i] : "Answer";
        if (ui_button((Rectangle){ 300 + (i % 2) * 330, 320 + (i / 2) * 64, 310, 48 },
                      label, send, false)) {
            ui_submit_answer(view->question_id, i);
        }
    }
}

static void draw_wrapped(int x, int y, int width, int size, Color color,
                         const char *text) {
    if (!text || !text[0]) return;
    int len = (int)strlen(text);
    int i = 0;
    for (int row = 0; row < 3 && i < len; row++) {
        char line[160];
        int take = 0;
        int last_space = -1;
        while (i + take < len && take < (int)sizeof(line) - 1) {
            line[take] = text[i + take];
            if (line[take] == ' ') last_space = take;
            line[take + 1] = '\0';
            if (MeasureText(line, size) > width) break;
            take++;
        }
        if (take == 0) break;
        if (i + take < len && last_space > 0) {
            line[last_space] = '\0';
            take = last_space + 1;
        }
        ui_text(x, y + row * (size + 6), size, color, line);
        i += take;
    }
}

static void draw_castle_detail(void) {
    int castle = g_picked - 6;
    Rectangle panel = { 340, 160, 600, 320 };
    char title[32];
    snprintf(title, sizeof(title), "Castle %d", castle);
    ui_panel(panel);
    ui_text(360, 176, 24, UI_TEXT, title);
    ui_text(360, 216, 16, UI_WARN,
            "NOT WIRED: GET_CASTLE_INFO, EQUIP_DEFENSE, ATTACK_CASTLE");
    ui_text(360, 248, 16, UI_MUTED, "Owner and defense are not loaded.");
    ui_text(360, 272, 16, UI_MUTED, "Castle questions are still a TV4 stub.");

    if (ui_button((Rectangle){ 820, 172, 100, 32 }, "Close", true, false)) {
        g_picked = 0;
        return;
    }
    if (ui_button((Rectangle){ 360, 320, 160, 36 }, "Equip", true, false)) {
        char line[80];
        /* TODO(ui-wire): send EQUIP_DEFENSE once TV4 defines the fields. */
        snprintf(line, sizeof(line), "NOT WIRED: EQUIP_DEFENSE castle %d", castle);
        view_set_toast(line, TOAST_UNWIRED);
    }
    if (ui_button((Rectangle){ 536, 320, 160, 36 }, "Attack", true, false)) {
        char line[80];
        /* TODO(ui-wire): send ATTACK_CASTLE once TV4 defines the fields. */
        snprintf(line, sizeof(line), "NOT WIRED: ATTACK_CASTLE castle %d", castle);
        view_set_toast(line, TOAST_UNWIRED);
    }
}

static void mine_lines(const ClientView *view, int index, char *line2, int n2,
                       char *line3, int n3) {
    const MineView *mine = &view->mines[index];
    if (!view->mines_known) {
        snprintf(line2, (size_t)n2, "No data");
        line3[0] = '\0';
        return;
    }
    snprintf(line2, (size_t)n2, "%s", mine->state[0] ? mine->state : "idle");
    if (mine->resource[0] && mine->miner[0]) {
        snprintf(line3, (size_t)n3, "%s  %s", mine->resource, mine->miner);
    } else if (mine->resource[0]) {
        snprintf(line3, (size_t)n3, "%s", mine->resource);
    } else if (mine->unlock_at > 0) {
        snprintf(line3, (size_t)n3, "unlock %ld", (long)mine->unlock_at);
    } else {
        line3[0] = '\0';
    }
}

static void castle_lines(const ClientView *view, int index, char *line2, int n2,
                         char *line3, int n3) {
    const CastleView *castle = &view->castles[index];
    if (!view->castles_known) {
        snprintf(line2, (size_t)n2, "No data");
        line3[0] = '\0';
        return;
    }
    if (castle->owner_name[0]) snprintf(line2, (size_t)n2, "%s", castle->owner_name);
    else if (castle->owner_team_id < 0) snprintf(line2, (size_t)n2, "Neutral");
    else snprintf(line2, (size_t)n2, "Team %d", castle->owner_team_id);
    snprintf(line3, (size_t)n3, "DEF %d", castle->def_total);
}

void screen_game(const ClientView *view) {
    DrawRectangle(0, 0, UI_WIDTH, BAR_H, UI_PANEL);
    ui_text(20, 18, 26, UI_TEXT, "Match");
    draw_elapsed(view);

    if (ui_button((Rectangle){ 130, 14, 100, 36 }, "Back", true, false)) {
        if (view->match_over) view_finish_to_lobby();
        else view_set_screen(SCREEN_LOBBY);
    }

    res_pair(480, 14, "Wood", view->resources_known, view->wood,
             view->delta_known, view->delta_wood);
    res_pair(600, 14, "Stone", view->resources_known, view->stone,
             view->delta_known, view->delta_stone);
    res_pair(720, 14, "Iron", view->resources_known, view->iron,
             view->delta_known, view->delta_iron);
    res_pair(840, 14, "Gold", view->resources_known, view->gold,
             view->delta_known, view->delta_gold);

    if (ui_button((Rectangle){ 1020, 14, 110, 36 }, "Shop", true, g_shop)) {
        g_shop = !g_shop;
        if (g_shop) {
            g_ranks = 0;
            g_picked = 0;
        }
    }
    if (ui_button((Rectangle){ 1144, 14, 116, 36 }, "Ranks", true, g_ranks)) {
        g_ranks = !g_ranks;
        if (g_ranks) {
            g_shop = 0;
            g_picked = 0;
        }
    }

    bool block = view->match_over || g_shop || g_ranks || g_picked;
    int x0 = grid_x();
    int mine_y = BAR_H + 36;
    ui_text(x0, BAR_H + 10, 16, UI_MUTED, "Mines");

    for (int i = 0; i < MINE_COUNT; i++) {
        int col = i % 3;
        int row = i / 3;
        Rectangle r = {
            x0 + col * (CELL_W + CELL_GAP),
            mine_y + row * (CELL_H + CELL_GAP),
            CELL_W,
            CELL_H
        };
        char title[16], line2[64], line3[64];
        snprintf(title, sizeof(title), "Mine %d", i + 1);
        mine_lines(view, i, line2, (int)sizeof(line2), line3, (int)sizeof(line3));
        if (draw_cell(r, !block, UI_ACCENT, title, line2, line3)) {
            g_picked = i + 1;
            g_resource = -1;
            g_shop = 0;
            g_ranks = 0;
        }
    }

    int mines_bottom = mine_y + 2 * CELL_H + CELL_GAP;
    int castle_y = mines_bottom + 32;
    ui_text(x0, mines_bottom + 8, 16, UI_MUTED, "Castles");

    for (int i = 0; i < CASTLE_COUNT; i++) {
        Rectangle r = {
            x0 + i * (CELL_W + CELL_GAP),
            castle_y,
            CELL_W,
            CELL_H
        };
        char title[16], line2[64], line3[64];
        snprintf(title, sizeof(title), "Castle %d", i + 1);
        castle_lines(view, i, line2, (int)sizeof(line2), line3, (int)sizeof(line3));
        if (draw_cell(r, !block, UI_WARN, title, line2, line3)) {
            g_picked = 7 + i;
            g_shop = 0;
            g_ranks = 0;
        }
    }

    if (IsKeyPressed(KEY_ESCAPE) && !view->match_over) {
        g_shop = 0;
        g_ranks = 0;
        g_picked = 0;
    }

    ui_text(24, 692, 16, UI_MUTED,
            "Castle equip and attack are not sent yet.");

    if (block) {
        DrawRectangle(0, BAR_H, UI_WIDTH, UI_HEIGHT - BAR_H, (Color){ 0, 0, 0, 140 });
    }
    if (view->match_over) draw_final(view);
    else if (g_shop) draw_shop(view);
    else if (g_ranks) draw_ranks(view);
    else if (g_picked >= 1 && g_picked <= 6) draw_mine_detail(view);
    else if (g_picked >= 7 && g_picked <= 9) draw_castle_detail();
}
