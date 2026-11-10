// =============================================================================
// File   : client/main.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Interactive Terminal Client — dual-thread CLI input & server push listener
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

static void print_help(void) {
    printf(ANSI_BOLD ANSI_CYAN "\n=== DANH SACH CAC LENH TERMINAL ===\n" ANSI_RESET);
    printf("  %sregister <user> <pass>%s   : Dang ky tai khoan moi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slogin <user> <pass>%s      : Dang nhap vao he thong\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %slogout%s                   : Dang xuat khoi phien hien tai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_create <name>%s       : Tao doi moi (tro thanh Leader)\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_list%s                : Xem danh sach cac doi trong phong cho\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %steam_kick <user>%s         : (Leader) Duoi thanh vien khoi doi\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sstart%s                    : (Leader) Bat dau tran dau 4 tieng\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %smines%s                    : Xem cau hoi mo va khai thac tai nguyen\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sshop <item> <sl>%s         : Mua vu khi / tuong phong thu\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %scastle_info%s              : Xem tinh trang phong thu 3 lau dai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %scastle_attack <id> <vu_khi>%s : Tan cong pha vo DEF lau dai\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %sclear%s                    : Xoa man hinh terminal\n", ANSI_YELLOW, ANSI_RESET);
    printf("  %squit / exit%s              : Thoat khoi tro choi\n\n", ANSI_YELLOW, ANSI_RESET);
}

int main(int argc, char *argv[]) {
    const char *host = "127.0.0.1";
    int port = 8888;

    if (argc >= 2) host = argv[1];
    if (argc >= 3) port = atoi(argv[2]);

    printf("Dang ket noi toi Server %s:%d ...\n", host, port);

    // -----------------------------------------------------------------------
    // 1. Ket noi Socket toi Server
    // -----------------------------------------------------------------------
    if (client_connect(host, port) < 0) {
        fprintf(stderr, "%sKhong the ket noi toi %s:%d! Hay chac chan rang Server da duoc bat.%s\n",
                ANSI_RED, host, port, ANSI_RESET);
        return 1;
    }

    tui_print_header();

    // -----------------------------------------------------------------------
    // 2. Khoi tao Receiver Thread nhan thong bao ngam tu Server
    // -----------------------------------------------------------------------
    pthread_t recv_tid;
    if (pthread_create(&recv_tid, NULL, client_receiver_thread, NULL) != 0) {
        fprintf(stderr, "Loi tao receiver thread!\n");
        client_disconnect();
        return 1;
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
        } else if (strcmp(cmd, "team_kick") == 0) {
            if (tokens < 2) {
                printf(ANSI_YELLOW "Cu phap: team_kick <username>\n" ANSI_RESET);
                cJSON_Delete(json);
                continue;
            }
            cJSON_AddStringToObject(json, "cmd", CMD_KICK_MEMBER);
            cJSON_AddStringToObject(data, "target", arg1);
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

        // Dung ngan 50ms de doi receiver in phan hoi truoc khi in prompt tiep theo
        usleep(50000);
    }

    // -----------------------------------------------------------------------
    // 4. Don dep ket noi
    // -----------------------------------------------------------------------
    client_disconnect();
    pthread_cancel(recv_tid);
    pthread_join(recv_tid, NULL);

    printf("Tam biet!\n");
    return 0;
}
