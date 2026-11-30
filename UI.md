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

Nút lâu đài vẫn bấm được và chỉ hiện toast `NOT WIRED`. Mỏ, cửa hàng và tài nguyên đã gửi lệnh. Ô nào chưa có payload thì `*_known` vẫn là 0 và màn hình hiện `--` hoặc `No data`.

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

Đã nối. Reply không kèm tên lệnh, nên client giữ một request đang chờ trong `view_begin_command`. Event không chiếm lượt đó.

Vào trận đang chạy thì cửa sổ gửi một lần `GET_RESOURCES`. `RESOURCE_TICK` và `MINE_UPDATE` cập nhật snapshot trên thread nhận. `MATCH_RESULT` giữ màn chơi và hiện hạng do server gửi, thứ tự vàng, sắt, đá, gỗ. Nút Back to lobby mới về lobby, không gửi lệnh rời trận.

| Chỗ trên UI | Lệnh hoặc event |
|---|---|
| Thanh Wood / Stone / Iron / Gold và `+delta` | `GET_RESOURCES`, `RESOURCE_TICK` |
| Shop, cột Owned, nút Buy | `my_stock`, `BUY_ITEM` với `data.item` |
| Ranks | `teams` trong `GET_RESOURCES` và `RESOURCE_TICK` |
| Ask question | `GET_QUESTION`, `scope = "mine"` |
| Nút đáp án | `SUBMIT_ANSWER`, `question_id`, `answer` |
| Ô mỏ | `my_mines`, rồi `MINE_UPDATE` |
| Kết trận | `MATCH_RESULT` |
| Ô lâu đài, Equip, Attack | chưa nối |

`CASTLE_OCCUPIED` vẫn toast `NOT WIRED`. Câu hỏi lâu đài vẫn là stub của TV4.

## Cách gắn sau

1. Giữ nguyên tên field trong `API.md` và `protocol.h`.
2. Thay toast `NOT WIRED` bằng `client_send_command`. Nhớ `view_begin_command` trước khi gửi, vì reply không echo tên lệnh.
3. Economy đã parse `GET_RESOURCES`, `GET_QUESTION`, `SUBMIT_ANSWER`, `BUY_ITEM`, `RESOURCE_TICK`, `MINE_UPDATE` và `MATCH_RESULT`. `castles_known` vẫn là 0.
4. `GAME_STARTED` mở màn chơi và cửa sổ gửi một `GET_RESOURCES`.
5. Bảng giá trong `screen_game.c` chỉ để hiện. Giá thật vẫn là bảng trong `economy.c`. Tên item gửi đi là `fence`, `wood_wall`, `stone_wall`, `legend_wall`, `ballista`, `catapult`, `cannon`.
6. Hạng trên UI đã sort theo vàng, sắt, đá, gỗ, cùng cách với `MATCH_RESULT`. Hai đội bằng cả bốn thì cùng hạng, đội sau nhảy số.

## Bố cục màn chơi

Cửa sổ 1280×720.

- Thanh trên: Back, Wood, Stone, Iron, Gold, Shop, Ranks.
- Lưới 3×2: Mine 1..6. Đây là sáu bãi khai thác riêng của đội.
- Hàng dưới: Castle 1..3.
- Shop và Ranks là panel đè lên bàn. Một panel tại một thời điểm.
