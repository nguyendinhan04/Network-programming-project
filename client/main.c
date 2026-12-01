// =============================================================================
// File   : client/main.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Client entry-point. Default is the Raylib window. --tui keeps the
//          terminal command loop. Socket bytes are unchanged either way.
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

#include "../common/protocol.h"
#include "../common/cJSON.h"
#include "net_client.h"
#include "terminal_ui.h"
#include "ui/ui.h"

static void print_help(void) {
    printf(ANSI_BOLD ANSI_CYAN "\n=== DANH SACH CAC LENH TERMINAL ===\n" ANSI_RESET);
    printf("  %sregister <user> <pass>%s   : Dang ky tai khoan moi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slogin <user> <pass>%s      : Dang nhap vao he thong\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slogout%s                   : Dang xuat khoi phien hien tai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slobby_list%s               : Xem danh sach Lobby\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slobby_create <name> [team]%s: Tao Lobby va team\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slobby_join <lobby_id>%s    : Tham gia Lobby\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slobby_leave%s              : Roi Lobby\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_create <name>%s       : Tao doi moi (tro thanh Leader)\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_list%s                : Xem danh sach cac doi trong phong cho\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_members [team_id]%s   : Xem thanh vien trong doi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_join <team_id>%s      : Gui yeu cau vao doi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_approve <id> <yes|no>%s : Duyet/tuchoi yeu cau tham gia\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_invite <user>%s       : (Leader) Moi nguoi choi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sinvite_respond <id> <yes|no>%s : Chap nhan/tu choi loi moi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_leave%s               : Roi doi hien tai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_disband%s             : (Leader) Giai tan doi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_kick <user>%s         : (Leader) Duoi thanh vien khoi doi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sready <on|off>%s           : Bat/tat trang thai san sang\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sstart%s                    : (Chu Lobby) Bat dau khi co >=2 team Ready\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %smines%s                    : Xem cau hoi mo va khai thac tai nguyen\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sshop <item> <sl>%s         : Mua vu khi / tuong phong thu\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %scastle_info%s              : Xem tinh trang phong thu 3 lau dai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %scastle_attack <id> <vu_khi>%s : Tan cong pha vo DEF lau dai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sclear%s                    : Xoa man hinh terminal\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %squit / exit%s              : Thoat khoi tro choi\n\n", ANSI_YELLOW, ANSI_RESET);
}

static void run_terminal(void) {
    tui_print_header();

    // -----------------------------------------------------------------------
    // 2. Khoi tao Receiver Thread nhan thong bao ngam tu Server
    // -----------------------------------------------------------------------
    pthread_t recv_tid;
    if (pthread_create(&recv_tid, NULL, client_receiver_thread, NULL) != 0) {
        fprintf(stderr, "Loi tao receiver thread!\n");
        client_disconnect();
        return;
    }

    // -----------------------------------------------------------------------
    // 3. Vong lap nhap lenh chinh tu ban phim
    // -----------------------------------------------------------------------
    char line[1024];
    while (1) {
        printf(ANSI_GREEN "[CLI] > " ANSI_RESET);
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) break;

        // Xoa ky tu xuong dong \n o cuoi chuoi
        line[strcspn(line, "\r\n")] = '\0';
        if (strlen(line) == 0) continue;

        // Tach token dau tien (command keyword)
        char cmd[64], arg1[64], arg2[64], arg3[64];
        cmd[0] = arg1[0] = arg2[0] = arg3[0] = '\0';
        int tokens = sscanf(line, "%63s %63s %63s %63s", cmd, arg1, arg2, arg3);

        if (strcmp(cmd, "quit") == 0 || strcmp(cmd, "exit") == 0) {
            printf("Dang ngat ket noi...\n");
            break;
        } else if (strcmp(cmd, "help") == 0) {
            print_help();
            continue;
        } else if (strcmp(cmd, "clear") == 0) {
            tui_clear_screen();
            tui_print_header();
            continue;
        }

        // Dong goi ban tin JSON theo cu phap router
        cJSON *json = cJSON_CreateObject();
        cJSON *data = cJSON_CreateObject();
        cJSON_AddItemToObject(json, "data", data);

        if (strcmp(cmd, "register") == 0) {
            if (tokens < 3) {
                printf(ANSI_YELLOW "Cu phap: register <username> <password>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_REGISTER);
            cJSON_AddStringToObject(data, "username", arg1);
            cJSON_AddStringToObject(data, "password", arg2);
        } else if (strcmp(cmd, "login") == 0) {
            if (tokens < 3) {
                printf(ANSI_YELLOW "Cu phap: login <username> <password>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_LOGIN);
            cJSON_AddStringToObject(data, "username", arg1);
            cJSON_AddStringToObject(data, "password", arg2);
        } else if (strcmp(cmd, "logout") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_LOGOUT);
        } else if (strcmp(cmd, "lobby_list") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_LIST_LOBBIES);
        } else if (strcmp(cmd, "lobby_create") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: lobby_create <lobby_name> [team_name]\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_CREATE_LOBBY);
            cJSON_AddStringToObject(data, "lobby_name", arg1);
            if (tokens >= 3) cJSON_AddStringToObject(data, "team_name", arg2);
        } else if (strcmp(cmd, "lobby_join") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: lobby_join <lobby_id>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            char *end = NULL;
            long lobby_id = strtol(arg1, &end, 10);
            if (!end || *end != '\0' || lobby_id <= 0 || lobby_id > 2147483647L) {
                printf(ANSI_YELLOW "lobby_id phai la so nguyen duong\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_JOIN_LOBBY);
            cJSON_AddNumberToObject(data, "lobby_id", (int)lobby_id);
        } else if (strcmp(cmd, "lobby_leave") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_LEAVE_LOBBY);
        } else if (strcmp(cmd, "team_create") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: team_create <team_name>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_CREATE_TEAM);
            cJSON_AddStringToObject(data, "team_name", arg1);
        } else if (strcmp(cmd, "team_list") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_LIST_TEAMS);
        } else if (strcmp(cmd, "team_members") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_LIST_MEMBERS);
            if (tokens >= 2) {
                char *end = NULL;
                long team_id = strtol(arg1, &end, 10);
                if (!end || *end != '\0' || team_id <= 0 || team_id > 2147483647L) {
                    printf(ANSI_YELLOW "team_id phai la so nguyen duong\n" ANSI_RESET);
                    cJSON_Delete(json);
                    continue;
                }
                cJSON_AddNumberToObject(data, "team_id", (int)team_id);
            }
        } else if (strcmp(cmd, "team_join") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: team_join <team_id>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            char *end = NULL;
            long team_id = strtol(arg1, &end, 10);
            if (!end || *end != '\0' || team_id <= 0 || team_id > 2147483647L) {
                printf(ANSI_YELLOW "team_id phai la so nguyen duong\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_REQUEST_JOIN);
            cJSON_AddNumberToObject(data, "team_id", (int)team_id);
        } else if (strcmp(cmd, "team_approve") == 0 || strcmp(cmd, "invite_respond") == 0) {
            if (tokens < 3 || (strcmp(arg2, "yes") != 0 && strcmp(arg2, "no") != 0)) {
                printf(ANSI_YELLOW "Cu phap: %s <id> <yes|no>\n" ANSI_RESET, cmd);
                cJSON_Delete(json);
                continue;
            }
            char *end = NULL;
            long action_id = strtol(arg1, &end, 10);
            if (!end || *end != '\0' || action_id <= 0 || action_id > 2147483647L) {
                printf(ANSI_YELLOW "id phai la so nguyen duong\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            if (strcmp(cmd, "team_approve") == 0) {
                cJSON_AddStringToObject(json, "cmd", CMD_APPROVE_JOIN);
                cJSON_AddNumberToObject(data, "request_id", (int)action_id);
            } else {
                cJSON_AddStringToObject(json, "cmd", CMD_RESPOND_INVITE);
                cJSON_AddNumberToObject(data, "invite_id", (int)action_id);
            }
            cJSON_AddBoolToObject(data, "accept", strcmp(arg2, "yes") == 0);
        } else if (strcmp(cmd, "team_invite") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: team_invite <username>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_INVITE_PLAYER);
            cJSON_AddStringToObject(data, "username", arg1);
        } else if (strcmp(cmd, "team_leave") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_LEAVE_TEAM);
        } else if (strcmp(cmd, "team_disband") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_DISBAND_TEAM);
        } else if (strcmp(cmd, "team_kick") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: team_kick <username>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_KICK_MEMBER);
            cJSON_AddStringToObject(data, "target", arg1);
        } else if (strcmp(cmd, "ready") == 0) {
            if (tokens < 2 || (strcmp(arg1, "on") != 0 && strcmp(arg1, "off") != 0)) {
                printf(ANSI_YELLOW "Cu phap: ready <on|off>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_TOGGLE_READY);
            cJSON_AddBoolToObject(data, "ready", strcmp(arg1, "on") == 0);
        } else if (strcmp(cmd, "start") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_START_GAME);
        } else if (strcmp(cmd, "resources") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_GET_RESOURCES);
        } else if (strcmp(cmd, "castle_info") == 0) {
            cJSON_AddStringToObject(json, "cmd", CMD_GET_CASTLE_INFO);
        } else {
            // Cho phep nguoi dung go thang lenh tuy y len Server
            cJSON_AddStringToObject(json, "cmd", cmd);
            if (tokens >= 2) cJSON_AddStringToObject(data, "arg1", arg1);
            if (tokens >= 3) cJSON_AddStringToObject(data, "arg2", arg2);
        }

        // Gui goi tin qua mang
        client_send_command(json);
        cJSON_Delete(json);
        usleep(50000);
    }

    client_disconnect();
    pthread_cancel(recv_tid);
    pthread_join(recv_tid, NULL);
    printf("Tam biet!\n");
}

static void run_window(const char *host, int port) {
    view_init();
    printf("Castle Wars window. Pass --tui for the terminal client.\n");

    pthread_t recv_tid;
    int have_thread = 0;

    if (client_connect(host, port) >= 0) {
        client_set_message_handler(view_on_message);
        view_set_link(1);
        if (pthread_create(&recv_tid, NULL, client_receiver_thread, NULL) != 0) {
            fprintf(stderr, "Loi tao receiver thread!\n");
            view_set_link(0);
            view_set_toast("Could not start the network thread. Preview still works.", TOAST_ERROR);
            client_disconnect();
        } else {
            have_thread = 1;
        }
    } else {
        view_set_link(0);
        view_set_toast("Could not connect. Login is unavailable. Preview still works.", TOAST_ERROR);
    }

    ui_run();

    if (have_thread) {
        client_disconnect();
        pthread_cancel(recv_tid);
        pthread_join(recv_tid, NULL);
    }
}

int main(int argc, char *argv[]) {
    const char *host = "127.0.0.1";
    int port = 8888;
    int use_tui = 0;
    int got_host = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tui") == 0) {
            use_tui = 1;
        } else if (!got_host) {
            host = argv[i];
            got_host = 1;
        } else {
            port = atoi(argv[i]);
        }
    }

    if (use_tui) {
        printf("Dang ket noi toi Server %s:%d ...\n", host, port);
        if (client_connect(host, port) < 0) {
            fprintf(stderr, "%sKhong the ket noi toi %s:%d! Hay chac chan rang Server da duoc bat.%s\n",
                    ANSI_RED, host, port, ANSI_RESET);
            return 1;
        }
        run_terminal();
        return 0;
    }

    run_window(host, port);
    return 0;
}
