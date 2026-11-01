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
| 15 | **Bắt đầu cuộc chơi** | 1 đ | Kiểm tra điều kiện sẵn sàng của các đội, phát lệnh khởi động trận đấu và đồng bộ thời gian đếm lùi 4 tiếng. |
| 16 | **Khởi tạo bản đồ** | 2 đ | Tạo lưới bản đồ gồm 6 bãi khai thác và 3 lâu đài với các chỉ số ban đầu, cấp phát ngân hàng câu hỏi trắc nghiệm mỏ. |
| 17 | **Khai thác tài nguyên** | 3 đ | Xử lý cơ chế giải trắc nghiệm mở mỏ tại 6 bãi (Gỗ, Đá, Sắt); luồng Ticker 30s tự động cộng dồn sản lượng định kỳ cho đội mở mỏ. Phạt đóng băng 60s khi trả lời sai. |
| 18 | **Mua vật phẩm phòng thủ/tấn công** | 2 đ | Hệ thống Shop: Trừ tài nguyên đội để chế tạo Tường (Fence, Wood/Stone/Legend Wall) hoặc Vũ khí (Ballista, Catapult, Cannon). |
| 19 | **Lấy thông tin tài nguyên các đội chơi** | 1 đ | API tra cứu kho tài nguyên hiện có của đội mình và bảng tổng sắp tài nguyên của các đội đối thủ. |
| 20 | **Xác định kết quả cuộc chơi** | 1 đ | Kết thúc trận khi hết giờ (4 tiếng) hoặc đạt điều kiện thắng; xếp hạng các đội theo thứ tự ưu tiên: $\text{Vàng} \longrightarrow \text{Sắt} \longrightarrow \text{Đá} \longrightarrow \text{Gỗ}$. |

---

### 👤 Thành viên 4: Công - Thủ Lâu Đài & Chiến đấu (10 điểm)
*Phụ trách hệ thống công thành, phòng ngự và tương tác đối kháng trực tiếp giữa các đội chơi.*

| STT | Tiêu chí đánh giá | Điểm | Nội dung thực hiện |
| :---: | :--- | :---: | :--- |
| 21 | **Trang bị vật phẩm phòng thủ** | 3 đ | Đội đang chiếm giữ lâu đài tiêu hao tường thành trong kho đồ để đắp nhiều lớp DEF bảo vệ lâu đài. |
| 22 | **Lấy thông tin phòng thủ của lâu đài** | 1 đ | API tra cứu trạng thái chi tiết của 3 lâu đài: Đội đang chiếm giữ, số lượng lớp DEF còn lại và loại tường phòng ngự. |
| 23 | **Tấn công vào lớp phòng thủ** | 3 đ | Đội công thành sử dụng vũ khí tương ứng trong kho (Ballista phá $\text{DEF} \le 1000$, Catapult $\le 3000$, Cannon $\le 8000$) để phá vỡ từng lớp khiên chắn. |
| 24 | **Chiếm đóng lâu đài** | 3 đ | Khi phá hết toàn bộ DEF, mở câu hỏi bảo vệ lâu đài; trả lời đúng sẽ chính thức đổi quyền chiếm đóng lâu đài (đổi cờ sở hữu, kích hoạt cơ chế sinh Vàng). |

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
  - Thiết kế cấu trúc dữ liệu bản đồ: 6 mỏ, tọa độ, sản lượng.
  - Chuẩn bị file dữ liệu ngân hàng câu hỏi trắc nghiệm `questions.json`.
- **Thành viên 4**:
  - Định nghĩa struct dữ liệu vật phẩm (Fences, Wall, Ballista, Catapult, Cannon).
  - Định nghĩa struct lưu trữ các lớp DEF bảo vệ của 3 lâu đài.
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
- **Thành viên 3**:
  - Hiện thực logic **Khởi tạo bản đồ**: Reset tài nguyên, nạp câu hỏi cho 6 bãi mỏ.
  - Hiện thực chức năng **Bắt đầu cuộc chơi**: Kiểm tra trạng thái sẵn sàng, phát lệnh Start Match và kích hoạt Ticker 30s.
- **Thành viên 4**:
  - Hiện thực API **Lấy thông tin phòng thủ lâu đài**: Trả về tình trạng 3 lâu đài khi trận đấu bắt đầu.
  - Dựng khung đồ họa hiển thị 3 lâu đài và cờ sở hữu trung lập ban đầu.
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
  - Hiện thực **Khai thác tài nguyên**: Trả lời trắc nghiệm mỏ; mở mỏ; ticker 30s cộng Gỗ/Đá/Sắt; phạt 60s khi trả lời sai.
  - Hiện thực **Mua vật phẩm**: Shop trừ tài nguyên, tăng số lượng vũ khí/tường trong kho đội.
  - Hiện thực **Lấy thông tin tài nguyên các đội chơi**: Tra cứu kho đội và bảng tổng sắp.
- **Thành viên 4**:
  - Hiện thực **Trang bị vật phẩm phòng thủ**: Đội giữ thành tiêu hao tường để tăng lớp DEF cho lâu đài.
  - Hiện thực **Tấn công vào lớp phòng thủ**: Đội công thành dùng vũ khí phá vỡ lớp DEF tương ứng.
  - Hiện thực **Chiếm đóng lâu đài**: Khi DEF = 0, giải câu hỏi bảo vệ thành; nếu đúng $\rightarrow$ Đổi cờ và quyền sở hữu.
- 🎯 **Cột mốc Tuần 3**: Chạy thử nghiệm trọn vẹn 1 ván đấu mô phỏng có khai thác mỏ, mua đồ, bắn sập tường và chiếm thành.

---

### TUẦN 4: Xác định Thắng Thua, Kiểm thử Tải & Hoàn tất Báo cáo
> **Mục tiêu**: Đóng gói sản phẩm hoàn chỉnh, kiểm thử chịu tải, hoàn thiện tài liệu báo cáo và luyện tập bảo vệ đạt điểm tối đa (40/40).

- **Thành viên 3 & 4**:
  - Hoàn thiện chức năng **Xác định kết quả cuộc chơi**:
    - Khi hết 4 tiếng (hoặc điều kiện thắng sớm), tính toán xếp hạng ưu tiên: $\text{Vàng} \longrightarrow \text{Sắt} \longrightarrow \text{Đá} \longrightarrow \text{Gỗ}$.
    - Gửi thông báo bảng vàng kết quả chung cuộc tới tất cả người chơi.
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

