# Castle Wars — IT4062 Network Programming Project

**Đại học Bách khoa Hà Nội · Môn Lập trình mạng (IT4062)**

Castle Wars là game chiến thuật nhiều người chơi, viết bằng C theo mô hình client–server qua TCP. Người chơi lập đội, trả lời câu hỏi để khai thác tài nguyên và tranh quyền kiểm soát lâu đài.

## Chạy trên VMware

Máy ảo VMware đi kèm đã có sẵn trình biên dịch và các thư viện cần thiết. Mở máy ảo, vào thư mục gốc của dự án và chạy:

```bash
make all
```

Mở hai terminal tại thư mục gốc của dự án. Ở terminal thứ nhất, khởi động server:

```bash
./bin/server 8080
```

Ở terminal thứ hai, mở client đồ họa:

```bash
./bin/client 127.0.0.1 8080
```

Để thử nhiều người chơi trên cùng máy ảo, mở thêm các phiên client và dùng một tài khoản riêng cho mỗi người.

## Đăng ký, đăng nhập và vào trận

1. Nhập **Username** và **Password**. Nếu chưa có tài khoản, bấm **Register** để đăng ký.
2. Bấm **Log in** để vào sảnh chờ.
3. Tạo hoặc tham gia phòng, sau đó tạo hoặc tham gia đội. Mỗi đội có tối đa 3 người.
4. Chủ phòng có thể bắt đầu trận khi có ít nhất 2 đội, mọi người đều đã vào đội và tất cả các đội đều sẵn sàng.

## Cách chơi

- **Khai thác tài nguyên.** Trả lời đúng câu hỏi ở mỏ để bắt đầu thu gỗ, đá hoặc sắt. Dùng tài nguyên để mua vũ khí và tường phòng thủ.
- **Chiếm và giữ lâu đài.** Mỗi trận có 3 lâu đài. Khi lâu đài không còn tường, đội trả lời đúng câu hỏi trước sẽ chiếm thành và nhận vàng định kỳ. Đội giữ thành có thể dựng thêm tường. Đội tấn công phá tường từ ngoài vào trong để mở câu hỏi chiếm thành.
- **Xếp hạng.** Trận kéo dài 4 giờ. Server xếp hạng theo lượng vàng, sau đó lần lượt so sánh sắt, đá và gỗ nếu bằng nhau.

## Phân công thành viên

| Thành viên | Phụ trách | Mã nguồn chính |
|---|---|---|
| **TV1** | Hạ tầng mạng, TCP Socket, phiên kết nối, đăng ký, đăng nhập, phân quyền và ghi log | `server/main.c`, `server/session.*`, `server/net_helpers.*`, `server/router.*`, `server/db_manager.*`, `server/modules/auth.*`, `common/logger.*`, `common/ring_buffer.*` |
| **TV2** | Quản lý phòng, đội chơi, thành viên và trạng thái sẵn sàng | `server/modules/team.*` |
| **TV3** | Vòng đời trận đấu, bản đồ, khai thác mỏ, tài nguyên và cửa hàng | `server/modules/economy.*` |
| **TV4** | Lâu đài, câu hỏi chiếm thành, tường phòng thủ và vũ khí | `server/modules/combat.*`, `server/member4/` |

## Cấu trúc thư mục

```text
Network-programming-project/
├── Makefile                # Build server, client và chạy các mục kiểm thử
├── README.md               # Hướng dẫn chạy và giới thiệu dự án
├── API.md                  # Lệnh và định dạng gói tin
├── BUSINESS.md             # Luật chơi
├── UI.md                   # Giao diện client
├── WORK_PLAN.md            # Kế hoạch triển khai
├── questions.json          # Ngân hàng câu hỏi khai thác mỏ
├── bin/                    # File thực thi, được tạo khi build
├── client/
│   ├── main.c              # Điểm vào của client
│   ├── net_client.*        # Kết nối TCP và nhận dữ liệu từ server
│   ├── terminal_ui.*       # Giao diện terminal
│   └── ui/                 # Giao diện Raylib
├── common/                 # Giao thức, cJSON, logger và bộ đệm dùng chung
├── server/
│   ├── main.c              # Điểm vào của server
│   ├── session.*           # Quản lý phiên kết nối
│   ├── router.*            # Điều phối lệnh
│   ├── db_manager.*        # Cơ sở dữ liệu tài khoản SQLite
│   ├── game_state.*        # Trạng thái phòng, đội và trận đấu
│   ├── modules/            # Xác thực, đội chơi, kinh tế và công thủ thành
│   └── member4/            # Ngân hàng câu hỏi lâu đài
├── tests/                  # Mã nguồn kiểm thử
└── documents/              # Tài liệu bổ sung
```

## Tài liệu kỹ thuật

- [API.md](API.md) mô tả các lệnh, phản hồi và sự kiện JSON giữa client và server.
- [BUSINESS.md](BUSINESS.md) trình bày chi tiết luật chơi và cách tính tài nguyên.
- [UI.md](UI.md) mô tả các màn hình của client đồ họa.
- [WORK_PLAN.md](WORK_PLAN.md) ghi lại kế hoạch triển khai theo từng hạng mục.
