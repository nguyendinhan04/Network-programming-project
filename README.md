# Castle Wars — IT4062 Network Programming Project

> **Trường:** Đại học Bách Khoa Hà Nội (HUST)  
> **Môn:** Lập trình mạng — IT4062  
> **Loại dự án:** Game chiến thuật Client-Server qua TCP Socket, viết bằng C

---

## Phân công thành viên

| Thành viên | Phụ trách | File chính |
|------------|-----------|------------|
| **TV1** | Hạ tầng mạng, Socket I/O, Xác thực & Phân quyền, Logger | `server/main.c`, `server/session.*`, `server/net_helpers.*`, `server/router.*`, `server/db_manager.*`, `server/modules/auth.*`, `common/logger.*`, `common/ring_buffer.*` |
| **TV2** | Quản lý đội chơi & Sảnh chờ (Lobby) | `server/modules/team.*` |
| **TV3** | Vòng đời trận đấu, Bản đồ, Khai thác mỏ & Shop | `server/modules/economy.*` |
| **TV4** | Công - Thủ thành, Lâu đài & Vũ khí | `server/modules/combat.c`, `server/modules/combat.h` |

---

## Cấu trúc thư mục

```
Network-programming-project/
├── Makefile
├── README.md
├── .gitignore
├── bin/                        # Compiled binaries (git-ignored)
├── common/
│   ├── cJSON.h / cJSON.c       # JSON parser (see below)
│   ├── protocol.h              # Shared constants, enums, structs, CMDs
│   ├── ring_buffer.h / .c      # Per-client receive buffer
│   └── logger.h / .c          # Event logger
├── server/
│   ├── main.c                  # Server entry-point (select() loop)
│   ├── game_state.h            # Central GameState singleton
│   ├── session.h / .c          # Client session table
│   ├── net_helpers.h / .c      # JSON send helpers
│   ├── router.h / .c           # Command dispatch table
│   ├── db_manager.h / .c       # SQLite user DB
│   ├── member4/                # Castle question bank
│   └── modules/
│       ├── auth.h / .c         # TV1: register / login
│       ├── team.h / .c         # TV2: team management
│       ├── economy.h / .c      # TV3: resources, shop, game lifecycle
│       └── combat.h / .c       # TV4: castle attack/defense
└── client/
    ├── main.c                  # Client entry-point (dual-thread)
    ├── net_client.h / .c       # TCP connection + receiver thread
    └── terminal_ui.h / .c     # ANSI terminal UI
```

---

## Dependencies

### cJSON (bắt buộc)

Tải cJSON về trước khi build:

```bash
curl -O https://raw.githubusercontent.com/DaveGamble/cJSON/master/cJSON.h
curl -O https://raw.githubusercontent.com/DaveGamble/cJSON/master/cJSON.c
# Đặt 2 file vào thư mục common/
```

### SQLite3

```bash
# Ubuntu/Debian
sudo apt install libsqlite3-dev

# Arch
sudo pacman -S sqlite

# macOS
brew install sqlite
```

Client đồ họa dùng Raylib. Xem [UI.md](UI.md) để cài Raylib và chạy client.

---

## Build

```bash
# Build cả server và client
make all

# Hoặc riêng lẻ
make server
make client

# Dọn dẹp
make clean
```

---

## Chạy

```bash
# Khởi động server trên cổng 8080
./bin/server 8080

# Kết nối client đến server
./bin/client 127.0.0.1 8080
```

Chạy server từ thư mục gốc của repo để nạp `server/member4/castle_questions.json`. Trong client Raylib, chọn một lâu đài trên màn hình trận để xem chủ thành và tường, gắn tường cho thành của đội, tấn công tường ngoài hoặc mở câu hỏi chiếm thành.

---

## Giao thức

Field từng lệnh tài nguyên, payload và biến nằm ở `API.md`. Luật chơi nằm ở `BUSINESS.md`. Kế hoạch theo từng tiêu chí nằm ở `WORK_PLAN.md`.

Client gửi lên server JSON 1 dòng kết thúc bằng `\r\n`:

```json
{"cmd": "LOGIN", "data": {"username": "alice", "password": "secret"}}
```

Server trả về:

```json
{"status": 200, "msg": "OK", "data": {"token": "uuid-here"}}
```

Server broadcast event:

```json
{"event": "RESOURCE_TICK", "payload": {"team_id": 1, "wood": 10}}
```

---

## Git workflow

```bash
# Mỗi TV làm trên nhánh riêng
git checkout -b feature/tv2-team-management

# Commit thường xuyên
git add server/modules/team.c
git commit -m "TV2: implement handle_create_team"

# Merge vào main qua Pull Request
```
