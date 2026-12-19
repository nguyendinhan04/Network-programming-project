// =============================================================================
// File   : client/ui/screen_game.c
// Purpose: Match board, mines, shop, resources, and castle combat.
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
static int g_combat_item = -1;

typedef struct {
    const char *id;
    const char *label;
    const char *cost;
    const char *stat;
    int         stock_index;
} ShopRow;

/* Display copy of the prices and combat values. The server remains the authority.
   These strings are not sent. Walls add DEF. Weapons deal ATK once. */
static const ShopRow SHOP[] = {
    { "fence",       "Fence",       "200 wood, 50 stone",               "DEF 200",  ITEM_FENCE },
    { "wood_wall",   "Wood wall",   "1000 wood, 100 stone, 100 iron",   "DEF 1000", ITEM_WOOD_WALL },
    { "stone_wall",  "Stone wall",  "200 wood, 1000 stone, 200 iron",   "DEF 3000", ITEM_STONE_WALL },
    { "legend_wall", "Legend wall", "1000 wood, 2000 stone, 1000 iron", "DEF 8000", ITEM_LEGEND_WALL },
    { "ballista",    "Ballista",    "1500 wood, 200 iron",              "ATK 1000", ITEM_BALLISTA },
    { "catapult",    "Catapult",    "400 wood, 1500 stone, 300 iron",   "ATK 3000", ITEM_CATAPULT },
    { "cannon",      "Cannon",      "500 wood, 2500 stone, 1800 iron",  "ATK 8000", ITEM_CANNON },
};

void screen_game_reset(void) {
    g_shop = 0;
    g_ranks = 0;
    g_picked = 0;
    g_resource = -1;
    g_question_open = 0;
    g_combat_item = -1;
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
    Rectangle panel = { 140, 88, 1000, 560 };
    ui_panel(panel);
    ui_text(160, 104, 24, UI_TEXT, "Shop");
    ui_text(160, 140, 16, UI_MUTED, "Walls add DEF. Weapons deal ATK once, then they are used up.");
    ui_text(160, 168, 16, UI_MUTED, "Item");
    ui_text(340, 168, 16, UI_MUTED, "Cost");
    ui_text(720, 168, 16, UI_MUTED, "Stat");
    ui_text(860, 168, 16, UI_MUTED, "Owned");

    if (ui_button((Rectangle){ 1020, 100, 100, 32 }, "Close", true, false)) {
        g_shop = 0;
    }

    int send = can_send(view);
    for (int i = 0; i < (int)(sizeof(SHOP) / sizeof(SHOP[0])); i++) {
        float y = 196 + i * 56;
        char owned[16];
        ui_text(160, (int)y + 8, 18, UI_TEXT, SHOP[i].label);
        ui_text(340, (int)y + 8, 16, UI_MUTED, SHOP[i].cost);
        ui_text(720, (int)y + 8, 18, UI_TEXT, SHOP[i].stat);
        if (!view->stock_known) snprintf(owned, sizeof(owned), "--");
        else snprintf(owned, sizeof(owned), "%d", view->stock[SHOP[i].stock_index]);
        ui_text(860, (int)y + 8, 18, UI_TEXT, owned);
        if (ui_button((Rectangle){ 980, y, 100, 32 }, "Buy", send, false)) {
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
    } else if (mine->unlock_at > 0 && view->match_clock_known && view->match_start > 0) {
        long at = (long)(mine->unlock_at - view->match_start);
        if (at < 0) at = 0;
        snprintf(line3, (size_t)n3, "opens %02ld:%02ld:%02ld",
                 at / 3600, (at % 3600) / 60, at % 60);
    } else {
        line3[0] = '\0';
    }
}

static void castle_lines(const ClientView *view, int index, char *line2, int n2,
                         char *line3, int n3) {
    const CastleView *castle = &view->castles[index];
    if (!castle->revision) {
        snprintf(line2, (size_t)n2, "No data");
        line3[0] = '\0';
        return;
    }
    if (castle->owner_name[0]) snprintf(line2, (size_t)n2, "%s", castle->owner_name);
    else if (castle->owner_team_id < 0) snprintf(line2, (size_t)n2, "Neutral");
    else snprintf(line2, (size_t)n2, "Team %d", castle->owner_team_id);
    snprintf(line3, (size_t)n3, "DEF %d", castle->def_total);
}

static const char *combat_item_label(const char *item) {
    for (int i = 0; i < ITEM_COUNT; i++) {
        if (strcmp(item, SHOP[i].id) == 0) return SHOP[i].label;
    }
    return item;
}

static void draw_castle_items(const ClientView *view, const CastleView *castle, bool own) {
    bool send = can_send(view);
    int first = own ? ITEM_FENCE : ITEM_BALLISTA;
    int end = own ? ITEM_BALLISTA : ITEM_COUNT;
    if (g_combat_item < first || g_combat_item >= end) g_combat_item = -1;

    ui_text(300, 376, 16, UI_MUTED, own ? "Team walls" : "Team weapons");
    if (ui_button((Rectangle){ 820, 364, 142, 32 }, "Refresh stock", send, false)) {
        ui_get_resources();
    }
    for (int i = first; i < end; i++) {
        char label[48];
        int stock = view->stock[SHOP[i].stock_index];
        if (view->stock_known) snprintf(label, sizeof(label), "%s (%d)", SHOP[i].label, stock);
        else snprintf(label, sizeof(label), "%s (--)", SHOP[i].label);
        if (ui_button((Rectangle){ 300 + (i - first) * 168, 410, 156, 38 },
                      label, send && stock > 0, g_combat_item == i)) {
            g_combat_item = i;
        }
    }

    bool wall_limit = own && castle->layer_count == MAX_DEF_LAYERS;
    bool has_item = g_combat_item >= 0 && view->stock[SHOP[g_combat_item].stock_index] > 0;
    if (ui_button((Rectangle){ 300, 470, 190, 38 }, own ? "Equip wall" : "Attack outer wall",
                  send && has_item && !wall_limit, false)) {
        ui_castle_item(castle, SHOP[g_combat_item].id, own);
    }
    if (wall_limit) ui_text(512, 480, 16, UI_MUTED, "Wall limit reached");
}

static void draw_castle_detail(const ClientView *view) {
    int index = g_picked - MINE_COUNT - 1;
    int id = index + 1;
    const CastleView *castle = &view->castles[index];
    char title[24], owner[64], defense[24];
    snprintf(title, sizeof(title), "Castle %d", id);
    ui_panel((Rectangle){ 280, 96, 720, 520 });
    ui_text(300, 112, 24, UI_TEXT, title);
    if (ui_button((Rectangle){ 860, 108, 100, 32 }, "Close", true, false)) {
        g_picked = 0;
        return;
    }
    bool send = can_send(view);
    if (ui_button((Rectangle){ 710, 108, 140, 32 }, "Refresh castle", send, false)) {
        ui_get_castles();
    }

    castle_lines(view, index, owner, sizeof(owner), defense, sizeof(defense));
    ui_text(300, 160, 20, UI_TEXT, owner);
    if (!castle->revision) return;
    ui_text(300, 194, 18, UI_MUTED, defense);
    bool own = view->my_team_id >= 0 && view->my_team_id == castle->owner_team_id;
    if (!own && castle->question_open) {
        if (ui_button((Rectangle){ 300, 232, 216, 36 }, "Open capture question", send, false)) {
            ui_get_castle_question(id);
        }
        if (view->question_known && view->question_castle == id) {
            draw_wrapped(300, 284, 660, 18, UI_TEXT, view->question_prompt);
            for (int i = 0; i < view->question_count; i++) {
                if (ui_button((Rectangle){ 300 + (i % 2) * 336, 376 + (i / 2) * 58, 320, 44 },
                              view->question_choices[i], send, false)) {
                    ui_submit_castle_answer(id, view->question_id, i);
                }
            }
        }
        return;
    }

    if (castle->layer_count > 0) {
        ui_text(300, 228, 16, UI_MUTED, "Walls (outermost first)");
        for (int i = 0; i < castle->layer_count; i++) {
            char line[80];
            snprintf(line, sizeof(line), "%d. %s   DEF %d", i + 1,
                     combat_item_label(castle->layers[i].item), castle->layers[i].defense);
            ui_text(300 + (i / 4) * 336, 254 + (i % 4) * 25, 17, UI_TEXT, line);
        }
    } else {
        ui_text(300, 228, 16, UI_MUTED, "No walls. Opponents can attempt capture.");
    }
    if (own || castle->layer_count > 0) draw_castle_items(view, castle, own);
}

void screen_game(const ClientView *view) {
    DrawRectangle(0, 0, UI_WIDTH, BAR_H, UI_PANEL);
    ui_text(20, 18, 26, UI_TEXT, "Match");
    draw_elapsed(view);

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
            g_picked = MINE_COUNT + 1 + i;
            g_combat_item = -1;
            g_shop = 0;
            g_ranks = 0;
        }
    }

    if (IsKeyPressed(KEY_ESCAPE) && !view->match_over) {
        g_shop = 0;
        g_ranks = 0;
        g_picked = 0;
    }

    if (block) {
        DrawRectangle(0, BAR_H, UI_WIDTH, UI_HEIGHT - BAR_H, (Color){ 0, 0, 0, 140 });
    }
    if (view->match_over) draw_final(view);
    else if (g_shop) draw_shop(view);
    else if (g_ranks) draw_ranks(view);
    else if (g_picked >= 1 && g_picked <= 6) draw_mine_detail(view);
    else if (block && g_picked > MINE_COUNT) draw_castle_detail(view);
}
