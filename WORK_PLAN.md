# KẾ HOẠCH PHÂN CÔNG CÔNG VIỆC & LỘ TRÌNH 4 TUẦN
## BÀI TẬP LỚN LẬP TRÌNH MẠNG (IT4062) - HUST

---

## 1. TỔNG QUAN PHÂN CHIA (4 THÀNH VIÊN $\times$ 10 ĐIỂM = 40 ĐIỂM)

Phương án phân chia dựa trên 24 tiêu chí chấm điểm chính thức của đề tài, đảm bảo:
- **Cân bằng điểm số tuyệt đối**: Mỗi thành viên chịu trách nhiệm đúng **10/40 điểm**.
- **Tính gắn kết cao (High Cohesion)**: Các công việc của từng người thuộc cùng một phân hệ logic, giảm thiểu phụ thuộc chéo.
- **Ranh giới công việc rõ ràng**: Mỗi người làm trọn vẹn từ Backend Logic trên Server đến API trao đổi và giao diện Client tương ứng.

| Thành viên | Vai trò | Trọng tâm phụ trách | Điểm |
| :--- | :--- | :--- | :---: |
| **Thành viên 1** | **Core Network & Auth Architect** | Hạ tầng mạng, Socket I/O, Xác thực & Phân quyền | **10 đ** |
| **Thành viên 2** | **Lobby & Social Manager** | Quản lý Đội chơi, Thành viên & Sảnh chờ | **10 đ** |
| **Thành viên 3** | **Game World & Economy Engine** | Vòng đời trận đấu, Bản đồ, Khai thác mỏ & Shop | **10 đ** |
| **Thành viên 4** | **Combat & Castle Mechanics** | Công - Thủ thành, Lâu đài & Vũ khí chiến đấu | **10 đ** |

---

## 2. CHI TIẾT 24 TIÊU CHÍ THEO TỪNG THÀNH VIÊN

### 👤 Thành viên 1: Hạ tầng Mạng, Xác thực & Hệ thống (10 điểm)
*Xây dựng khung xương kết nối Client - Server, đảm bảo chuẩn truyền nhận socket, bảo mật phiên và ghi nhật ký hoạt động.*

| STT | Tiêu chí đánh giá | Điểm | Nội dung thực hiện |
| :---: | :--- | :---: | :--- |
| 1 | **Xử lý truyền dòng** | 1 đ | Thiết kế Ring Buffer chống dính gói (packet sticking) và phân mảnh (fragmentation); đóng/tách gói tin qua ký tự phân tách `\r\n`. |
| 2 | **Cài đặt cơ chế vào/ra socket trên server** | 2 đ | Triển khai mô hình I/O Multiplexing (`select()` / `poll()`) kết hợp POSIX Thread (`pthread`) xử lý đa kết nối đồng thời. |
| 3 | **Đăng ký và quản lý tài khoản** | 2 đ | Lưu trữ thông tin tài khoản người dùng an toàn vào DB (SQLite/file nhúng), kiểm tra trùng lặp username, đổi mật khẩu. |
| 4 | **Đăng nhập và quản lý phiên** | 2 đ | Xác thực tài khoản, cấp phát `session_token`, quản lý trạng thái online/offline, ngăn chặn đăng nhập trùng lặp. |
| 5 | **Kiểm soát quyền truy cập** | 2 đ | Kiểm tra quyền và trạng thái người chơi trước khi thực thi lệnh (chưa đăng nhập, không có quyền Leader, vi phạm trạng thái trận đấu). |
| 6 | **Ghi log hoạt động** | 1 đ | Module ghi log hệ thống (`logger.c`), lưu trữ toàn bộ sự kiện kết nối, giao dịch tài nguyên, công thành ra file log kèm timestamp. |

---

### 👤 Thành viên 2: Quản lý Đội chơi & Sảnh chờ (10 điểm)
*Phụ trách toàn bộ trải nghiệm sảnh chờ (Lobby), tương tác xã hội giữa các người chơi trước khi bước vào trận đấu.*

| STT | Tiêu chí đánh giá | Điểm | Nội dung thực hiện |
| :---: | :--- | :---: | :--- |
| 7 | **Tạo đội chơi** | 1 đ | Khởi tạo phòng/đội mới, người tạo tự động trở thành Đội trưởng (Leader). |
| 8 | **Xóa đội chơi** | 1 đ | Đội trưởng giải tán đội, tự động đưa các thành viên còn lại về trạng thái tự do. |
| 9 | **Liệt kê danh sách đội chơi** | 1 đ | Tra cứu danh sách các đội đang chờ trong phòng sảnh và số lượng thành viên hiện tại (tối đa 3 người/đội). |
| 10 | **Liệt kê danh sách thành viên trong đội** | 1 đ | Xem danh sách thành viên trong một đội, hiển thị vai trò (Leader/Member) và trạng thái sẵn sàng (Ready). |
| 11 | **Yêu cầu tham gia một đội và phê duyệt** | 2 đ | Người chơi tự do gửi request xin vào đội $\rightarrow$ Gửi thông báo tới Leader $\rightarrow$ Leader duyệt chấp nhận / từ chối. |
| 12 | **Mời tham gia vào đội và phê duyệt** | 2 đ | Đội gửi lời mời gia nhập tới người chơi tự do $\rightarrow$ Người chơi nhận được thông báo và duyệt chấp nhận / từ chối. |
| 13 | **Rời đội** | 1 đ | Thành viên tự ý rời khỏi đội (nếu Leader rời thì tự động chuyển quyền Leader cho thành viên kế tiếp hoặc giải tán đội). |
| 14 | **Xóa thành viên khỏi đội** | 1 đ | Đội trưởng kick một thành viên cụ thể ra khỏi đội. |

---

### 👤 Thành viên 3: Vòng đời Trận đấu, Bản đồ & Kinh tế (10 điểm)
*Phụ trách luồng chơi chính (In-game loop), hệ thống kinh tế tài nguyên, ngân hàng câu hỏi mỏ và bộ đếm giờ trận đấu.*

| STT | Tiêu chí đánh giá | Điểm | Nội dung thực hiện |
| :---: | :--- | :---: | :--- |
| 15 | **Bắt đầu cuộc chơi** | 1 đ | `START_GAME`: mọi đội có người đều `is_ready`. Phát `GAME_STARTED` kèm `start_time`, `end_time` (đủ 4 giờ). Không có thắng sớm. |
| 16 | **Khởi tạo bản đồ** | 2 đ | Mỗi đội một bộ 6 bãi riêng, trống, không tranh chấp. 3 lâu đài dùng chung, trung lập, chưa có tường. Nạp 18 câu mỏ cố định, giống nhau cho mọi đội. |
| 17 | **Khai thác tài nguyên** | 3 đ | Một người được giữ nhiều bãi, mỗi bãi một người và một loại. Đúng câu thì ra gỗ 30 / đá 15 / sắt 5 mỗi 30 giây; đổi loại bằng câu của loại mới trên đúng bãi đó. Sai thì khóa đúng bãi 120 giây, các bãi khác của người đó vẫn chạy. Tick cộng thêm 5 vàng mỗi lâu đài đang giữ. Đào không khóa mua, bắn hay chiếm thành. |
| 18 | **Mua vật phẩm phòng thủ/tấn công** | 2 đ | `BUY_ITEM`: trừ gỗ, đá, sắt theo bảng giá, cộng `stock` của đội. Thiếu tài nguyên thì không trừ một phần. Gắn tường và bắn là việc của TV4. |
| 19 | **Lấy thông tin tài nguyên các đội chơi** | 1 đ | `GET_RESOURCES`: gỗ, đá, sắt, vàng của mọi đội. `stock` và 6 bãi chỉ trả cho đội của người hỏi. |
| 20 | **Xác định kết quả cuộc chơi** | 1 đ | Tick thấy hết 4 giờ thì dừng trận, xếp hạng $\text{Vàng} \longrightarrow \text{Sắt} \longrightarrow \text{Đá} \longrightarrow \text{Gỗ}$, broadcast `MATCH_RESULT`. Hòa cả bốn thì đồng hạng. |

---

### 👤 Thành viên 4: Công - Thủ Lâu Đài & Chiến đấu (10 điểm)
*Phụ trách hệ thống công thành, phòng ngự và tương tác đối kháng trực tiếp giữa các đội chơi.*

| STT | Tiêu chí đánh giá | Điểm | Nội dung thực hiện |
| :---: | :--- | :---: | :--- |
| 21 | **Trang bị vật phẩm phòng thủ** | 3 đ | Chủ lâu đài trừ tường trong `stock` và gắn thành nhiều lớp. Lớp gắn sau nằm ngoài cùng. Vừa chiếm xong, DEF = 0, câu hỏi đang mở; gắn lớp đầu thì đóng câu chiếm thành. |
| 22 | **Lấy thông tin phòng thủ của lâu đài** | 1 đ | `GET_CASTLE_INFO`: chủ, các lớp từ ngoài vào trong, DEF từng lớp. Hết lớp thì DEF = 0 và câu hỏi đang mở. |
| 23 | **Tấn công vào lớp phòng thủ** | 3 đ | `ATTACK_CASTLE`: một vũ khí phá một lớp khi ATK ≥ DEF lớp ngoài cùng. Ballista 1000, Catapult 3000, Cannon 8000. Yếu hơn thì từ chối, vũ khí còn trong kho. |
| 24 | **Chiếm đóng lâu đài** | 3 đ | Nhiều đội nộp cùng câu; đáp án đúng đầu tiên chiếm ngay, đổi câu ngay, câu cũ hết hiệu lực. Còn tường thì phải phá hết lớp rồi mới được nộp câu. Vàng do tick của TV3 cộng theo chủ tại mỗi mốc 30 giây. |

---

## 3. KẾ HOẠCH TRIỂN KHAI CHI TIẾT TRONG 4 TUẦN

```mermaid
gantt
    title KẾ HOẠCH BÀI TẬP LỚN 4 TUẦN
    dateFormat  YYYY-MM-DD
    section Tuần 1: Nền tảng & Auth
    Thống nhất Giao thức JSON & Socket Buffer     :done, t1_proto, 2026-11-02, 3d
    I/O Multiplexing, Đăng ký, Đăng nhập (TV1)    :active, t1_auth, 2026-11-02, 6d
    Khung sườn Client & Form Auth (TV2)          :active, t1_ui, 2026-11-03, 5d
    Thiết kế Cấu trúc Map & Quiz DB (TV3)        :t1_map, 2026-11-04, 4d
    Thiết kế Chỉ số Lâu đài & Vật phẩm (TV4)     :t1_castle, 2026-11-04, 4d
    section Tuần 2: Sảnh chờ & Trận đấu
    Kiểm soát Quyền & Module Logger (TV1)        :t2_perm, 2026-11-09, 5d
    Quản lý Đội & Sảnh chờ Lobby (TV2)          :t2_team, 2026-11-09, 6d
    Khởi tạo Bản đồ & Bắt đầu trận đấu (TV3)     :t2_start, 2026-11-10, 5d
    Thông tin Phòng thủ & Radar Lâu đài (TV4)    :t2_info, 2026-11-10, 5d
    section Tuần 3: Gameplay Loop
    Tối ưu Đa luồng & Push Notification (TV1)    :t3_sync, 2026-11-16, 5d
    Hộp thoại Quiz & Bảng tin Realtime (TV2)     :t3_notif, 2026-11-16, 5d
    Khai thác Mỏ, Ticker 30s & Shop (TV3)        :t3_econ, 2026-11-16, 6d
    Trang bị Thủ & Bắn phá Công thành (TV4)      :t3_war, 2026-11-16, 6d
    section Tuần 4: Tích hợp & Đóng gói
    Xác định Thắng Thua & Tính điểm (TV3, TV4)   :t4_end, 2026-11-23, 3d
    Audit Log, Stress test & Fix lỗi (TV1)       :t4_stress, 2026-11-23, 4d
    Hoàn thiện Giao diện & Hiệu ứng (TV2)        :t4_ui_fin, 2026-11-23, 4d
    Viết Báo cáo & Luyện tập Vấn đáp (Cả nhóm)   :t4_repo, 2026-11-26, 4d
```

---

### TUẦN 1: Kiến trúc Nền tảng, Thống nhất Protocol & Khởi tạo Môi trường
> **Mục tiêu**: Kết nối Client - Server thành công qua TCP Raw Socket; gửi/nhận JSON không dính gói; test hoàn tất Đăng ký / Đăng nhập.

- **Cả nhóm**:
  - Họp thống nhất cấu trúc bản tin JSON: `{"cmd": string, "session_id": string, "data": object}`.
  - Phân tách gói bằng delimiter `\r\n`.
  - Khởi tạo Git Repo, chia các nhánh làm việc.
- **Thành viên 1**:
  - Dựng Server C với I/O Multiplexing (`select()` / `poll()`).
  - Viết module **Ring Buffer** tách/ghép stream byte.
  - Thiết kế DB người dùng (SQLite hoặc File binary); viết API Đăng ký, Đăng nhập, cấp Session.
- **Thành viên 2**:
  - Xây dựng network client (Python raw socket) kết nối đến Server C.
  - Thiết kế UI màn hình Đăng ký / Đăng nhập.
- **Thành viên 3**:
  - Đặt `TeamMine mines[6]` và `int stock[ITEM_COUNT]` trên từng đội. Bãi có `site_id`, `miner_idx`, `has_target`, `target`, `unlock_at`.
  - Chốt hằng số: sản lượng 30 / 15 / 5 / 5, `MINE_LOCK_SEC = 120`, `MINE_COUNT = 6`.
  - Soạn `questions.json`: 18 câu mỏ, khóa `(site_id, resource)`, giống nhau cho mọi đội.
- **Thành viên 4**:
  - Định nghĩa `ItemId` dùng chung với shop của TV3 (4 tường, 3 vũ khí) và giá trị DEF / ATK.
  - Lâu đài giữ danh sách lớp theo thứ tự gắn, lớp cuối là lớp ngoài cùng. Cung cấp hàm gắn câu hỏi đầu để TV3 gọi trong `START_GAME`.
- 🎯 **Cột mốc Tuần 1**: Đăng ký tài khoản mới $\rightarrow$ Đăng nhập $\rightarrow$ Server trả về token thành công.

---

### TUẦN 2: Quản lý Đội chơi (Lobby) & Khởi tạo Trận đấu
> **Mục tiêu**: Hoàn thiện toàn bộ giai đoạn sảnh chờ (Lobby). Người chơi tạo đội, mời người khác, sẵn sàng và bắt đầu trận đấu thành công.

- **Thành viên 1**:
  - Hiện thực **Kiểm soát quyền truy cập** (Role-based & State-based check).
  - Viết module **Ghi log** (`logger.c`) ghi nhận toàn bộ hoạt động vào file `server.log`.
- **Thành viên 2**:
  - Hiện thực trọn bộ 8 API Đội: Tạo đội, Xóa đội, Danh sách đội, Danh sách thành viên, Yêu cầu vào đội & Duyệt, Mời vào đội & Duyệt, Rời đội, Xóa thành viên.
  - Thiết kế UI Sảnh chờ: Danh sách phòng, nút Tạo đội, bảng thành viên và nút Sẵn sàng/Bắt đầu.
  - Gán `Team.is_ready` trước khi đội trưởng bấm bắt đầu. TV3 chỉ đọc cờ này.
- **Thành viên 3**:
  - `START_GAME`: từ chối nếu trận đang chạy hoặc còn đội chưa ready. Reset kho tài nguyên và `stock`, cấp 6 bãi trống cho mỗi đội, đưa 3 lâu đài về trung lập, gọi TV4 gắn câu đầu.
  - Ghi `start_time` / `end_time`, đặt `is_running = 1`, chuyển thành viên sang `STATE_IN_GAME`, broadcast `GAME_STARTED`.
- **Thành viên 4**:
  - `GET_CASTLE_INFO`: chủ, từng lớp, DEF. Lúc mới start cả 3 lâu đài trung lập và DEF = 0.
- 🎯 **Cột mốc Tuần 2**: Người chơi vào sảnh, ghép đội 3 người, Đội trưởng nhấn Start $\rightarrow$ Bản đồ trận đấu hiển thị đồng bộ trên các Client.

---

### TUẦN 3: Gameplay Loop - Khai thác Mỏ, Shop & Công - Thủ Thành
> **Mục tiêu**: Hoàn chỉnh 100% vòng lặp gameplay: Giải câu hỏi mỏ $\rightarrow$ Nhận tài nguyên định kỳ $\rightarrow$ Mua sắm $\rightarrow$ Đắp tường thủ / Bắn phá chiếm lâu đài.

- **Thành viên 1**:
  - Đảm bảo an toàn luồng (`pthread_mutex_t`) bảo vệ tài nguyên đội và trạng thái lâu đài.
  - Xây dựng cơ chế **Server Broadcast/Push Notification** gửi biến động trận đấu đến các client.
- **Thành viên 2**:
  - Thiết kế giao diện hộp thoại Popup giải câu hỏi trắc nghiệm.
  - Thiết kế bảng tin biến động trận đấu (Notification Feed) ở góc màn hình.
- **Thành viên 3**:
  - `GET_QUESTION` / `SUBMIT_ANSWER` với `scope = "mine"`. Đúng thì đặt mục tiêu bãi; sai thì `unlock_at = now + 120`, gỡ người khỏi bãi. Broadcast `MINE_UPDATE` trong đội.
  - Tick 30 giây: cộng sản lượng bãi đang có mục tiêu và không khóa, cộng 5 vàng mỗi lâu đài có chủ, broadcast `RESOURCE_TICK`.
  - `BUY_ITEM` cộng `stock`. `GET_RESOURCES` trả tài nguyên mọi đội, kho đồ và 6 bãi của đội mình.
  - Cùng `cmd` câu hỏi: nếu `scope = "castle"` thì gọi handler của TV4.
- **Thành viên 4**:
  - Gắn tường trừ `stock`, thêm lớp ngoài cùng. Hết lớp thì câu chiếm thành mở; có lớp thì đóng.
  - `ATTACK_CASTLE` so ATK với DEF lớp ngoài cùng. Phá được thì xóa một lớp và tiêu một vũ khí.
  - `SUBMIT_ANSWER` scope lâu đài: đáp án đúng đầu tiên đổi chủ và đổi câu ngay. Câu cũ hết hiệu lực.
- 🎯 **Cột mốc Tuần 3**: Chạy thử nghiệm trọn vẹn 1 ván đấu mô phỏng có khai thác mỏ, mua đồ, bắn sập tường và chiếm thành.

---

### TUẦN 4: Xác định Thắng Thua, Kiểm thử Tải & Hoàn tất Báo cáo
> **Mục tiêu**: Đóng gói sản phẩm hoàn chỉnh, kiểm thử chịu tải, hoàn thiện tài liệu báo cáo và luyện tập bảo vệ đạt điểm tối đa (40/40).

- **Thành viên 3**:
  - Trong tick, khi `now >= end_time`: đặt `is_running = 0`, xếp hạng vàng → sắt → đá → gỗ, broadcast `MATCH_RESULT`, đưa người chơi về `STATE_IN_TEAM`.
  - Không có điều kiện thắng sớm.
- **Thành viên 1**:
  - Hoàn thiện **Ghi log hoạt động**: Lưu chi tiết toàn bộ lịch sử trận đấu vào `match_history.log`.
  - Viết script test ngắt kết nối đột ngột, dính gói tốc độ cao để đảm bảo Server không bao giờ crash.
- **Thành viên 2**:
  - Tinh chỉnh giao diện: Màn hình kết thúc trận, bảng vàng vinh danh, làm mượt trải nghiệm người dùng.
- **Cả nhóm**:
  - Tổ chức test trận đấu nhiều đội chơi cùng lúc trên mạng nội bộ (LAN).
  - Viết tài liệu Báo cáo BTL (Mô hình kiến trúc, thiết kế giao thức mạng, cấu trúc dữ liệu, giải pháp kỹ thuật).
  - Chuẩn bị slide thuyết trình và diễn tập trả lời câu hỏi vấn đáp lý thuyết mạng.
- 🎯 **Cột mốc Tuần 4**: Sản phẩm hoàn chỉnh 100%, tài liệu đầy đủ, sẵn sàng bảo vệ đồ án.

