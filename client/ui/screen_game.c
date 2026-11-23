// =============================================================================
// File   : client/ui/screen_game.c
// Purpose: Match board. Nine cells, resource bar, shop, standings.
//          Nothing on this screen is sent. Display fields stay empty until
//          view_on_message learns the payloads. See UI.md.
// =============================================================================

#include "ui.h"
#include <stdio.h>
#include <string.h>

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

static void res_pair(int x, int y, const char *name, int known, int value) {
    char buf[16];
    ui_text(x, y, 14, UI_MUTED, name);
    if (!known) snprintf(buf, sizeof(buf), "--");
    else snprintf(buf, sizeof(buf), "%d", value);
    ui_text(x, y + 16, 20, UI_TEXT, buf);
}

static int cmp_resources(const TeamRow *a, const TeamRow *b) {
    if (a->gold != b->gold) return (a->gold > b->gold) ? 1 : -1;
    if (a->iron != b->iron) return (a->iron > b->iron) ? 1 : -1;
    if (a->stone != b->stone) return (a->stone > b->stone) ? 1 : -1;
    if (a->wood != b->wood) return (a->wood > b->wood) ? 1 : -1;
    return 0;
}

static void sort_teams(TeamRow *rows, int n) {
    for (int i = 1; i < n; i++) {
        TeamRow key = rows[i];
        int j = i - 1;
        while (j >= 0 && cmp_resources(&rows[j], &key) < 0) {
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
    ui_text(220, 140, 16, UI_WARN, "NOT WIRED: BUY_ITEM, GET_RESOURCES");
    ui_text(220, 168, 16, UI_MUTED, "Item");
    ui_text(420, 168, 16, UI_MUTED, "Cost");
    ui_text(820, 168, 16, UI_MUTED, "Owned");

    if (ui_button((Rectangle){ 960, 100, 100, 32 }, "Close", true, false)) {
        g_shop = 0;
    }

    for (int i = 0; i < (int)(sizeof(SHOP) / sizeof(SHOP[0])); i++) {
        float y = 196 + i * 56;
        char owned[16];
        ui_text(220, (int)y + 8, 18, UI_TEXT, SHOP[i].label);
        ui_text(420, (int)y + 8, 16, UI_MUTED, SHOP[i].cost);
        if (!view->stock_known) snprintf(owned, sizeof(owned), "--");
        else snprintf(owned, sizeof(owned), "%d", view->stock[SHOP[i].stock_index]);
        ui_text(820, (int)y + 8, 18, UI_TEXT, owned);
        if (ui_button((Rectangle){ 900, y, 100, 32 }, "Buy", true, false)) {
            char line[96];
            /* TODO(ui-wire): send BUY_ITEM with data.item = SHOP[i].id. */
            snprintf(line, sizeof(line), "NOT WIRED: BUY_ITEM %s", SHOP[i].id);
            view_set_toast(line, TOAST_UNWIRED);
        }
    }
}

static void draw_ranks(const ClientView *view) {
    Rectangle panel = { 280, 100, 720, 500 };
    ui_panel(panel);
    ui_text(300, 116, 24, UI_TEXT, "Standings");
    ui_text(300, 152, 16, UI_WARN, "NOT WIRED: GET_RESOURCES, RESOURCE_TICK, MATCH_RESULT");
    ui_text(300, 180, 16, UI_MUTED, "Order: gold, iron, stone, wood.");

    if (ui_button((Rectangle){ 860, 112, 100, 32 }, "Close", true, false)) {
        g_ranks = 0;
    }

    ui_text(300, 216, 16, UI_MUTED, "Rank");
    ui_text(370, 216, 16, UI_MUTED, "Team");
    ui_text(560, 216, 16, UI_MUTED, "Gold");
    ui_text(640, 216, 16, UI_MUTED, "Iron");
    ui_text(720, 216, 16, UI_MUTED, "Stone");
    ui_text(820, 216, 16, UI_MUTED, "Wood");

    if (!view->teams_known) {
        ui_text(300, 260, 18, UI_TEXT, "No standings yet.");
        return;
    }
    if (view->team_count <= 0) {
        ui_text(300, 260, 18, UI_TEXT, "No teams in the match.");
        return;
    }

    int n = view->team_count;
    if (n > MAX_TEAMS) n = MAX_TEAMS;
    TeamRow rows[MAX_TEAMS];
    memcpy(rows, view->teams, (size_t)n * sizeof(TeamRow));
    sort_teams(rows, n);

    int rank = 1;
    for (int i = 0; i < n; i++) {
        if (i > 0 && cmp_resources(&rows[i], &rows[i - 1]) != 0) rank = i + 1;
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

static const char *resource_name(int id) {
    if (id == 0) return "wood";
    if (id == 1) return "stone";
    if (id == 2) return "iron";
    return "";
}

static void draw_mine_detail(void) {
    int site = g_picked;
    Rectangle panel = { 340, 120, 600, 420 };
    char title[32];
    snprintf(title, sizeof(title), "Mine %d", site);
    ui_panel(panel);
    ui_text(360, 136, 24, UI_TEXT, title);
    ui_text(360, 172, 16, UI_WARN, "NOT WIRED: GET_QUESTION, SUBMIT_ANSWER, MINE_UPDATE");
    ui_text(360, 204, 16, UI_MUTED, "Question text arrives with GET_QUESTION.");

    if (ui_button((Rectangle){ 820, 132, 100, 32 }, "Close", true, false)) {
        g_picked = 0;
        g_resource = -1;
        return;
    }

    const char *names[] = { "Wood", "Stone", "Iron" };
    for (int i = 0; i < 3; i++) {
        if (ui_button((Rectangle){ 360 + i * 140, 240, 124, 36 },
                      names[i], true, g_resource == i)) {
            g_resource = i;
        }
    }

    if (ui_button((Rectangle){ 360, 296, 200, 36 }, "Ask question", true, false)) {
        char line[96];
        if (g_resource < 0) {
            view_set_toast("Select wood, stone, or iron first.", TOAST_INFO);
        } else {
            /* TODO(ui-wire): send GET_QUESTION
               data.scope = "mine", data.site_id, data.resource. */
            snprintf(line, sizeof(line),
                     "NOT WIRED: GET_QUESTION site %d resource %s",
                     site, resource_name(g_resource));
            view_set_toast(line, TOAST_UNWIRED);
        }
    }

    ui_text(360, 348, 16, UI_MUTED, "Answers 0 to 3. Choices are not loaded.");
    for (int i = 0; i < 4; i++) {
        char label[16];
        snprintf(label, sizeof(label), "Answer %d", i);
        if (ui_button((Rectangle){ 360 + (i % 2) * 200, 376 + (i / 2) * 44, 180, 36 },
                      label, true, false)) {
            char line[96];
            /* TODO(ui-wire): send SUBMIT_ANSWER
               data.scope = "mine", data.question_id, data.answer. */
            snprintf(line, sizeof(line),
                     "NOT WIRED: SUBMIT_ANSWER site %d answer %d", site, i);
            view_set_toast(line, TOAST_UNWIRED);
        }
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

    if (ui_button((Rectangle){ 130, 14, 100, 36 }, "Back", true, false)) {
        view_set_screen(SCREEN_LOBBY);
    }

    res_pair(520, 14, "Wood", view->resources_known, view->wood);
    res_pair(640, 14, "Stone", view->resources_known, view->stone);
    res_pair(760, 14, "Iron", view->resources_known, view->iron);
    res_pair(880, 14, "Gold", view->resources_known, view->gold);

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

    bool block = g_shop || g_ranks || g_picked;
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

    if (IsKeyPressed(KEY_ESCAPE)) {
        g_shop = 0;
        g_ranks = 0;
        g_picked = 0;
    }

    ui_text(24, 640, 16, UI_MUTED,
            "Local preview. Clicks on this screen are not sent.");

    if (g_shop || g_ranks || g_picked) {
        DrawRectangle(0, BAR_H, UI_WIDTH, UI_HEIGHT - BAR_H, (Color){ 0, 0, 0, 140 });
    }
    if (g_shop) draw_shop(view);
    else if (g_ranks) draw_ranks(view);
    else if (g_picked >= 1 && g_picked <= 6) draw_mine_detail();
    else if (g_picked >= 7 && g_picked <= 9) draw_castle_detail();
}
