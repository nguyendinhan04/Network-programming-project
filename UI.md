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

## Đã nối

Ba lệnh này dùng đúng field client terminal đang gửi. `token` vẫn do `client_send_command` gắn vào, trừ `LOGIN` và `REGISTER`.

| Việc trên UI | Lệnh | Khi thành công |
|---|---|---|
| Log in | `LOGIN` | Vào Lobby. Toast là `msg` của server |
| Register | `REGISTER` | Ở lại màn đăng nhập. Toast là `msg` của server |
| Log out | `LOGOUT` | Về màn đăng nhập |

Mất kết nối thì toast `Disconnected from server.` Client không tự nối lại.

## Màn chơi

Đã nối. Reply không kèm tên lệnh, nên client giữ một request đang chờ trong `view_begin_command`. Event không chiếm lượt đó.

Khi vào trận, cửa sổ gửi `GET_RESOURCES` rồi `GET_CASTLE_INFO`. `RESOURCE_TICK` và `MINE_UPDATE` cập nhật snapshot trên thread nhận. `MATCH_RESULT` giữ màn chơi và hiện hạng do server gửi, thứ tự vàng, sắt, đá, gỗ. Nút Back to lobby mới về lobby, không gửi lệnh rời trận.

| Chỗ trên UI | Lệnh hoặc event |
|---|---|
| Thanh Wood / Stone / Iron / Gold và `+delta` | `GET_RESOURCES`, `RESOURCE_TICK` |
| Shop, cột Owned, nút Buy | `my_stock`, `BUY_ITEM` với `data.item` |
| Ranks | `teams` trong `GET_RESOURCES` và `RESOURCE_TICK` |
| Ask question | `GET_QUESTION`, `scope = "mine"` |
| Nút đáp án | `SUBMIT_ANSWER`, `question_id`, `answer` |
| Ô mỏ | `my_mines`, rồi `MINE_UPDATE` |
| Kết trận | `MATCH_RESULT` |
| Chủ thành và lớp phòng thủ từ ngoài vào trong | `GET_CASTLE_INFO`, `CASTLE_UPDATED`, `CASTLE_OCCUPIED` |
| Equip wall và Attack outer wall | `EQUIP_DEFENSE` hoặc `ATTACK_CASTLE` với `castle_id`, `item` và `expected_revision` |
| Câu hỏi chiếm thành | `GET_QUESTION` và `SUBMIT_ANSWER` với `scope = "castle"` và `castle_id` |

Chọn một ô lâu đài để mở chi tiết. Với thành của đội mình, chọn tường rồi bấm **Equip wall**. Với thành đối phương còn tường, chọn vũ khí rồi bấm **Attack outer wall**. Khi thành chưa có tường và thuộc đội khác hoặc còn trung lập, bấm **Open capture question** rồi chọn đáp án. Bấm **Refresh stock** để đọc lại kho sau khi đồng đội mua hoặc dùng vật phẩm.

## Bố cục màn chơi

Cửa sổ 1280×720.

- Thanh trên: Back, Wood, Stone, Iron, Gold, Shop, Ranks.
- Lưới 3×2: Mine 1..6. Đây là sáu bãi khai thác riêng của đội.
- Hàng dưới: Castle 1..3.
- Shop và Ranks là panel đè lên bàn. Một panel tại một thời điểm.
