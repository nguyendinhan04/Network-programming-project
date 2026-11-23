# Nhật ký thay đổi — Thành viên 4

Đọc file này trước khi sửa code. Sau mỗi lượt làm việc, thêm mục mới ở đầu danh sách. Ghi ngày, task, file thay đổi, kết quả kiểm thử thực tế và điểm cần tiếp tục. Giải thích chi tiết và hướng dẫn chạy lại trong [DOCUMENTATION_MEMBER4.md](DOCUMENTATION_MEMBER4.md).

## 2026-11-22 — TV4-04B · Nộp đáp án và tranh chiếm thành

- Thêm chấm đáp án thành trong `server/member4/combat.c`. Đáp án đúng đầu tiên đổi chủ, đổi câu, tăng revision và gọi helper lịch vàng của TV3. Phát `CASTLE_OCCUPIED` sau khi nhả khóa.
- Radar hỗ trợ chọn và nộp đáp án, báo sai hoặc chiếm thành, cập nhật chủ qua event. Demo TCP có hai danh tính Blue Team và Red Team.
- Bổ sung `test_combat_economy` trong `Makefile.member4` và `tests/member4/`. `test_combat` qua trên MinGW và WSL. Test tích hợp WSL xác minh ticker thật cộng 5 vàng cho chủ mới, cùng hồi quy câu mỏ và shop. TCP hai đội và thao tác Raylib trên Xvfb đều qua.
- Server tích hợp còn thiếu `handle_toggle_ready` của TV2. Task tiếp theo theo kế hoạch là TV4-05.

## 2026-11-22 — TV4-04A · Lượt mở và câu hỏi lâu đài

- Triển khai `GET_QUESTION` scope `castle` trong `server/member4/combat.c`. Dùng revision của thành đang mở để cấp ID, đóng lượt khi gắn lớp đầu và cấp ID mới khi phá lớp cuối hoặc sang trận mới.
- Radar trong `client/member4/radar.c` hiển thị câu và bốn phương án. Dùng hợp đồng TV4 trong `common/member4_radar.h` để đối chiếu lượt mở với snapshot. Bổ sung demo TCP và test trong `tests/member4/`.
- `test_combat` qua trên MinGW và WSL với `-Werror`. Đã kiểm tra quyền, đóng và mở lại câu, ID qua các trận, hai kết nối TCP và thao tác `Open question` trên Raylib trong Xvfb.
- Server tích hợp còn thiếu `handle_toggle_ready` của TV2. Xử lý gửi đáp án, tranh chiếm và đổi chủ thuộc TV4-04B.

## 2026-11-21 — TV4-03B · Bắn phá lớp ngoài cùng

- Triển khai `ATTACK_CASTLE` trong `server/member4/combat.c`. Kiểm tra quyền, revision, kho và ATK. Bắn trúng phá một lớp, tiêu một vũ khí và phát `CASTLE_UPDATED`. Phá lớp cuối mở lại câu hỏi, giữ chủ thành và lịch vàng.
- Radar trong `client/member4/radar.c` hiển thị ATK của từng vũ khí, DEF lớp ngoài, lớp vừa phá và số vũ khí còn lại. Demo TCP và ca kiểm thử bổ sung nằm trong `tests/member4/`.
- `test_combat` qua trên MinGW và WSL với `-Werror`, gồm bắn yếu, bằng ngưỡng, phá lớp cuối và hai lệnh cùng revision. Đã xác minh response và event qua hai kết nối TCP, đồng thời bấm chọn vũ khí và bắn qua Raylib trong Xvfb.
- Build tích hợp còn thiếu `handle_toggle_ready` của TV2. Task kế tiếp theo kế hoạch là TV4-04A cho ID lượt mở và lấy câu hỏi.

## 2026-11-21 — TV4-03A · Gắn tường phòng thủ

- Thêm `EQUIP_DEFENSE` trong `server/member4/combat.c`. Kiểm tra quyền, revision, sức chứa và kho trong cùng vùng khóa, rồi gắn tường ngoài cùng, tiêu đúng một món và phát `CASTLE_UPDATED`.
- Nối lựa chọn tường và nút `Equip wall` vào `client/member4/radar.c`. Cập nhật hằng số protocol riêng của TV4 trong `common/member4_radar.h`, mở lệnh trong demo TCP và bổ sung test ở `tests/member4/`.
- `test_combat` qua trên MinGW và WSL với `-Werror`, gồm giới hạn lớp 8/9, thứ tự lỗi và hai phiên tranh món cuối. Demo TCP xác minh event tới kết nối thứ hai và chỉ response có số lượng kho. Đã bấm `Wood wall` và `Equip wall` hai lần trong cửa sổ Raylib trên Xvfb, xác minh lần thứ hai gửi revision mới.
- `server_member4` tới bước link trên WSL và vẫn thiếu `handle_toggle_ready` của TV2. Task kế tiếp là TV4-03B cho bắn phá.

## 2026-11-21 — TV4-02 · Sửa build radar trên WSL

- `Makefile.member4` tự dùng Raylib 5.5 đã giải nén trong thư mục build trên Linux x86_64 khi `pkg-config` không tìm được Raylib. Đã chạy thành công `make -f Makefile.member4 castle_radar` mặc định và kiểm thử lại TCP cùng các nút radar trên WSL.

## 2026-11-21 — TV4-02 · Toán cơ bản và radar lâu đài

- Thêm module `server/member4`, bảng DEF/ATK và ngân hàng riêng gồm tám câu toán cơ bản bằng tiếng Anh. Kiểm tra ngân hàng trước khi mở cổng server. Khởi tạo ba thành trung lập và cấp revision mới cho mỗi trận.
- Hoàn thành `GET_CASTLE_INFO`, demo TCP localhost và cửa sổ Raylib để xem từng thành. Snapshot trả lớp ngoài trước và giữ nội dung câu, đáp án, kho và lịch vàng trên server.
- Bộ test C chạy qua trên MinGW và WSL. Đã xác minh TCP với hai kết nối và bấm cả ba thành cùng `Refresh all` trong cửa sổ Raylib. Bản game tích hợp dừng ở bước link do thiếu `handle_toggle_ready` của TV2. TV4-03A tiếp tục phần gắn tường và cập nhật radar.

## 2026-11-21 — TV4-01 · Xác minh baseline và tạo khung kiểm thử

- Thêm `Makefile.member4`, `tests/member4/test_combat.c` và header tương thích MinGW chỉ dùng cho test. Fixture dựng hai đội, kho, phiên người chơi và ba thành để gọi trực tiếp module combat.
- Chạy `gmake -f Makefile.member4 test_combat "CFLAGS=-g -Wall -Wextra -Werror"` thành công. Baseline server Windows thiếu header socket POSIX, client thiếu header Raylib. Phép link cô lập xác nhận `handle_toggle_ready` chưa được định nghĩa.
- Chốt quyền, mã lỗi, thứ tự kiểm tra, cách thay module khi build và hướng làm panel Raylib riêng trong tài liệu TV4. Lượt tiếp theo là TV4-02, triển khai chuẩn bị câu, snapshot và radar.

## 2026-11-21 — Lưu kế hoạch và quy tắc triển khai

- Mốc cơ sở là branch `combat-castle`, commit `0848a99`.
- Tạo [WORK_PLAN_MEMBER4.md](WORK_PLAN_MEMBER4.md), changelog và tài liệu tiến độ tiếng Việt.
- Chưa triển khai hoặc chạy build/test gameplay. TV4-01 là task đầu tiên khi được giao.

## Mẫu cho các lượt tiếp theo

```text
## YYYY-MM-DD — TV4-XX · Tên task

- Thay đổi:
- File:
- Kiểm thử và kết quả:
- Việc còn lại hoặc điểm chặn:
```
