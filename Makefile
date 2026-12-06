# =============================================================================
# File   : Makefile
# Author : TV1 (Hạ tầng mạng)
# Purpose: Build server and client binaries
# =============================================================================

CC      = gcc
CFLAGS  = -Wall -Wextra -pthread -g -Icommon -Iserver -Iclient
LIBS    = -lsqlite3 -lpthread

# ---------------------------------------------------------------------------
# Raylib – linked into the client only. The server does not use it.
#
# Option A (recommended on Ubuntu): install from source into /usr/local
#   Then pkg-config raylib will work automatically.
#
# Option B: point RAYLIB_DIR at the extracted pre-built package, e.g.:
#   make client RAYLIB_DIR=/home/user/raylib-5.0_linux_amd64
#
# Option C (pre-built in system paths, e.g. Ubuntu 23.04+):
#   sudo apt install libraylib-dev  → pkg-config works automatically.
# ---------------------------------------------------------------------------
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
  # macOS – Homebrew
  RAYLIB_PREFIX := $(shell brew --prefix raylib 2>/dev/null)
  ifeq ($(RAYLIB_PREFIX),)
    RAYLIB_PREFIX := /opt/homebrew
  endif
  RAYLIB_CFLAGS := -I$(RAYLIB_PREFIX)/include
  RAYLIB_LIBS   := -L$(RAYLIB_PREFIX)/lib -lraylib \
                   -framework OpenGL -framework Cocoa \
                   -framework IOKit -framework CoreVideo

else ifdef RAYLIB_DIR
  # Linux – manual pre-built directory (Option B)
  RAYLIB_CFLAGS := -I$(RAYLIB_DIR)/include
  RAYLIB_LIBS   := -L$(RAYLIB_DIR)/lib -lraylib -lGL -lm -ldl -lrt -lX11

else
  # Linux – try pkg-config first, then fall back to system paths (Option A/C)
  _PKG_CFLAGS := $(shell pkg-config --cflags raylib 2>/dev/null)
  _PKG_LIBS   := $(shell pkg-config --libs   raylib 2>/dev/null)
  ifneq ($(strip $(_PKG_LIBS)),)
    RAYLIB_CFLAGS := $(_PKG_CFLAGS)
    RAYLIB_LIBS   := $(_PKG_LIBS)
  else
    # Last resort: assume Raylib headers/libs are in system default paths
    RAYLIB_CFLAGS :=
    RAYLIB_LIBS   := -lraylib -lGL -lm -ldl -lrt -lX11
  endif
endif

BIN_DIR   = bin
SRV_BIN   = $(BIN_DIR)/server
CLI_BIN   = $(BIN_DIR)/client

# ---------- Server sources ----------
SRV_SRCS = server/main.c \
           server/session.c \
           server/game_state.c \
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
           client/ui/view.c \
           client/ui/widgets.c \
           client/ui/ui.c \
           client/ui/screen_login.c \
           client/ui/screen_lobby.c \
           client/ui/screen_game.c \
           common/ring_buffer.c \
           common/logger.c \
           common/cJSON.c

SRV_OBJS = $(SRV_SRCS:.c=.o)
CLI_OBJS = $(CLI_SRCS:.c=.o)

$(CLI_OBJS): CFLAGS += $(RAYLIB_CFLAGS)

.PHONY: all server client clean test_rb test_logger test_db test_session test_router test_team test_yield test_client_view

all: server client

server: $(BIN_DIR) $(SRV_OBJS)
	$(CC) $(CFLAGS) -o $(SRV_BIN) $(SRV_OBJS) $(LIBS)
	@echo ">>> Server built: $(SRV_BIN)"

client: $(BIN_DIR) $(CLI_OBJS)
	$(CC) $(CFLAGS) -o $(CLI_BIN) $(CLI_OBJS) $(LIBS) $(RAYLIB_LIBS)
	@echo ">>> Client built: $(CLI_BIN)"

test_rb: $(BIN_DIR) common/ring_buffer.c tests/test_ring_buffer.c
	$(CC) $(CFLAGS) -Icommon common/ring_buffer.c tests/test_ring_buffer.c -o $(BIN_DIR)/test_ring_buffer
	@echo ">>> Running RingBuffer Unit Tests:"
	./$(BIN_DIR)/test_ring_buffer

test_logger: $(BIN_DIR) common/logger.c tests/test_logger.c
	$(CC) $(CFLAGS) -Icommon common/logger.c tests/test_logger.c -o $(BIN_DIR)/test_logger $(LIBS)
	@echo ">>> Running Logger Unit Tests:"
	./$(BIN_DIR)/test_logger

test_db: $(BIN_DIR) server/db_manager.c tests/test_db_manager.c
	$(CC) $(CFLAGS) -Icommon -Iserver server/db_manager.c tests/test_db_manager.c -o $(BIN_DIR)/test_db_manager $(LIBS)
	@echo ">>> Running Database Manager Unit Tests:"
	./$(BIN_DIR)/test_db_manager

test_session: $(BIN_DIR) server/session.c common/ring_buffer.c tests/test_session.c
	$(CC) $(CFLAGS) -Icommon -Iserver server/session.c common/ring_buffer.c tests/test_session.c -o $(BIN_DIR)/test_session $(LIBS)
	@echo ">>> Running Session Manager Unit Tests:"
	./$(BIN_DIR)/test_session

test_router: $(BIN_DIR) $(filter-out server/main.c, $(SRV_SRCS)) tests/test_router.c
	$(CC) $(CFLAGS) -Icommon -Iserver $(filter-out server/main.c, $(SRV_SRCS)) tests/test_router.c -o $(BIN_DIR)/test_router $(LIBS)
	@echo ">>> Running Router & Access Control Unit Tests:"
	./$(BIN_DIR)/test_router

test_team: $(BIN_DIR) $(filter-out server/main.c, $(SRV_SRCS)) tests/test_team.c
	$(CC) $(CFLAGS) -Icommon -Iserver $(filter-out server/main.c, $(SRV_SRCS)) tests/test_team.c -o $(BIN_DIR)/test_team $(LIBS)
	@echo ">>> Running Lobby & Team Management Unit Tests:"
	./$(BIN_DIR)/test_team

test_yield: $(BIN_DIR) $(filter-out server/main.c, $(SRV_SRCS)) tests/test_yield.c
	$(CC) $(CFLAGS) -Icommon -Iserver $(filter-out server/main.c, $(SRV_SRCS)) tests/test_yield.c -o $(BIN_DIR)/test_yield $(LIBS)
	@echo ">>> Running Per-Lobby Economy Unit Tests:"
	./$(BIN_DIR)/test_yield

test_client_view: $(BIN_DIR) client/ui/view.c common/cJSON.c tests/test_client_view.c
	$(CC) $(CFLAGS) -Icommon -Iclient client/ui/view.c common/cJSON.c tests/test_client_view.c -o $(BIN_DIR)/test_client_view -lpthread
	@echo ">>> Running Client Team Roster Tests:"
	./$(BIN_DIR)/test_client_view

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(SRV_OBJS) $(CLI_OBJS)
	rm -rf $(BIN_DIR)
	@echo ">>> Cleaned."
