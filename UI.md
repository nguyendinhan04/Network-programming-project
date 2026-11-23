# Castle Wars UI

Cửa sổ Raylib của client. Chữ trên màn hình là tiếng Anh. Font mặc định chỉ có ASCII, nên chuỗi server trả về cần giữ dạng không dấu như hiện tại.

Server và nội dung JSON không đổi. File này chỉ mô tả phía client.

## Chạy

Cần [Raylib](https://www.raylib.com/) (`brew install raylib` trên macOS).

```bash
make client
./bin/client                 # cửa sổ, 127.0.0.1:8888
./bin/client 127.0.0.1 8888
./bin/client --tui           # client terminal cũ
```

Cửa sổ vẫn mở nếu chưa có server. Log in và Register tắt. Preview vẫn xem được lobby và bàn chơi.

`Esc` đóng panel trên màn chơi. `Esc` không thoát chương trình. Đóng bằng nút cửa sổ.

## File

```text
client/main.c              --tui giữ vòng terminal; mặc định gọi ui_run()
client/net_client.c        thêm callback. Byte trên socket không đổi
client/ui/view.c           snapshot có mutex
client/ui/widgets.c        nút, ô chữ, panel
client/ui/ui.c             vòng vẽ và LOGIN / REGISTER / LOGOUT
client/ui/screen_login.c
client/ui/screen_lobby.c
client/ui/screen_game.c
```

Thread nhận ghi snapshot. Thread cửa sổ copy một lần mỗi frame rồi mới vẽ. Không gọi `Draw*` từ thread nhận.

Chỗ chưa nối grep được bằng `TODO(ui-wire)` và chữ `NOT WIRED` trên màn hình.

## Đã nối

Ba lệnh này dùng đúng field client terminal đang gửi. `token` vẫn do `client_send_command` gắn vào, trừ `LOGIN` và `REGISTER`.

| Việc trên UI | Lệnh | Khi thành công |
|---|---|---|
| Log in | `LOGIN` | Vào Lobby. Toast là `msg` của server |
| Register | `REGISTER` | Ở lại màn đăng nhập. Toast là `msg` của server |
| Log out | `LOGOUT` | Về màn đăng nhập |

Mất kết nối thì toast `Disconnected from server.` Client không tự nối lại.

## Chưa nối

Nút vẫn bấm được. Bấm thì chỉ hiện toast `NOT WIRED: ...` và không gửi gì. Ô tài nguyên hiện `--`, ô mỏ và lâu đài hiện `No data`, vì cờ `*_known` trong `ClientView` đang là 0. Đừng đổi các cờ đó thành 1 khi chưa parse payload, nếu không số 0 sẽ trông như trận thật.

### Lobby

`server/modules/team.c` còn hàm rỗng, gửi xuống sẽ không có reply.

| Chỗ trên UI | Lệnh cần gắn sau |
|---|---|
| Refresh | `LIST_TEAMS` |
| Dòng Members | `LIST_MEMBERS` |
| Create team | `CREATE_TEAM`, field `data.team_name` |
| Ready | `TOGGLE_READY` |
| Start match | `START_GAME` |
| Preview match | Không có lệnh. Chỉ đổi màn hình local |

Chưa có nút, handler cũng đang là stub: `INVITE_PLAYER`, `REQUEST_JOIN`, `APPROVE_JOIN`, `RESPOND_INVITE`, `LEAVE_TEAM`, `KICK_MEMBER`, `DISBAND_TEAM`.

### Màn chơi

| Chỗ trên UI | Lệnh hoặc event |
|---|---|
| Thanh Wood / Stone / Iron / Gold | `GET_RESOURCES`, rồi `RESOURCE_TICK` |
| Shop, cột Owned, nút Buy | `GET_RESOURCES` (`my_stock`), `BUY_ITEM` với `data.item` |
| Ranks | `GET_RESOURCES` (`teams`), `RESOURCE_TICK`, `MATCH_RESULT` |
| Ô mỏ, Ask question | `GET_QUESTION` với `scope = "mine"` |
| Answer 0..3 | `SUBMIT_ANSWER` |
| Trạng thái ô mỏ | `MINE_UPDATE` |
| Ô lâu đài, Equip, Attack | `GET_CASTLE_INFO`, `EQUIP_DEFENSE`, `ATTACK_CASTLE` |
| Mở màn chơi khi trận bắt đầu | event `GAME_STARTED` |

Event tới client thì `view_on_message` chỉ toast `NOT WIRED: event <tên>` rồi bỏ payload. Các event đó gồm `GAME_STARTED`, `RESOURCE_TICK`, `MINE_UPDATE`, `MATCH_RESULT`, `CASTLE_OCCUPIED`, `TEAM_UPDATE`, `TEAM_INVITE`, `JOIN_REQUEST`.

Câu hỏi lâu đài (`scope = "castle"`) vẫn do TV4 trả 500. Chưa gắn.

Back trên màn chơi chỉ quay lại Lobby trên máy mình. Không có lệnh rời trận.

## Cách gắn sau

1. Giữ nguyên tên field trong `API.md` và `protocol.h`.
2. Thay toast `NOT WIRED` bằng `client_send_command`. Nhớ `view_begin_command` trước khi gửi, vì reply không echo tên lệnh.
3. Trong `view_on_message`, nhánh `g_pending` đang có comment `TODO(ui-wire)`. Parse `data` vào `ClientView` rồi đặt `resources_known`, `stock_known`, `teams_known`, `mines_known`, `castles_known`.
4. `GAME_STARTED` thì `view_set_screen(SCREEN_GAME)`.
5. Bảng giá trong `screen_game.c` chỉ để hiện. Giá thật vẫn là bảng trong `economy.c`. Tên item gửi đi là `fence`, `wood_wall`, `stone_wall`, `legend_wall`, `ballista`, `catapult`, `cannon`.
6. Hạng trên UI đã sort theo vàng, sắt, đá, gỗ, cùng cách với `MATCH_RESULT`. Hai đội bằng cả bốn thì cùng hạng, đội sau nhảy số.

## Bố cục màn chơi

Cửa sổ 1280×720.

- Thanh trên: Back, Wood, Stone, Iron, Gold, Shop, Ranks.
- Lưới 3×2: Mine 1..6. Đây là sáu bãi khai thác riêng của đội.
- Hàng dưới: Castle 1..3.
- Shop và Ranks là panel đè lên bàn. Một panel tại một thời điểm.
