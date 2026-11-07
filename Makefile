# =============================================================================
# File   : Makefile
# Author : TV1 (Hạ tầng mạng)
# Purpose: Build server and client binaries
# =============================================================================

CC      = gcc
CFLAGS  = -Wall -Wextra -pthread -g -Icommon -Iserver -Iclient
LIBS    = -lsqlite3 -lpthread

BIN_DIR   = bin
SRV_BIN   = $(BIN_DIR)/server
CLI_BIN   = $(BIN_DIR)/client

# ---------- Server sources ----------
SRV_SRCS = server/main.c \
           server/session.c \
           server/net_helpers.c \
           server/router.c \
           server/db_manager.c \
           server/modules/auth.c \
           server/modules/team.c \
           server/modules/economy.c \
           server/modules/combat.c \
           common/ring_buffer.c \
           common/logger.c \
           common/cJSON.c

# ---------- Client sources ----------
CLI_SRCS = client/main.c \
           client/net_client.c \
           client/terminal_ui.c \
           common/ring_buffer.c \
           common/logger.c \
           common/cJSON.c

SRV_OBJS = $(SRV_SRCS:.c=.o)
CLI_OBJS = $(CLI_SRCS:.c=.o)

.PHONY: all server client clean

all: server client

server: $(BIN_DIR) $(SRV_OBJS)
	$(CC) $(CFLAGS) -o $(SRV_BIN) $(SRV_OBJS) $(LIBS)
	@echo ">>> Server built: $(SRV_BIN)"

client: $(BIN_DIR) $(CLI_OBJS)
	$(CC) $(CFLAGS) -o $(CLI_BIN) $(CLI_OBJS) $(LIBS)
	@echo ">>> Client built: $(CLI_BIN)"

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(SRV_OBJS) $(CLI_OBJS)
	rm -rf $(BIN_DIR)
	@echo ">>> Cleaned."
