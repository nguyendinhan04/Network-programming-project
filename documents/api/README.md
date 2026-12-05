# Hướng Dẫn Đóng Góp & Cấu Trúc Tài Liệu API (OpenAPI Specification)

Thư mục `documents/api` chứa toàn bộ đặc tả giao diện lập trình (API / Protocol Specification) của hệ thống game **Castle Wars** theo chuẩn **OpenAPI 3.1.0**.

Dù hệ thống sử dụng kết nối **TCP Socket (Framed JSON over TCP with CRLF delimiter)**, việc ánh xạ sang chuẩn OpenAPI giúp:
- Tận dụng hệ sinh thái phong phú của OpenAPI/Swagger: Swagger Editor, Swagger UI, Postman, Prism mock server, v.v.
- Dễ dàng tra cứu các lệnh (`cmd`), schema payload `data`, mã phản hồi `status` và mô hình dữ liệu.
- Giúp từng thành viên trong nhóm phụ trách từng module riêng biệt mà không bị xung đột (conflict) git.

---

## 1. Cấu Trúc Thư Mục

```text
documents/api/
├── README.md               # Hướng dẫn này
├── openapi.yaml            # File đặc tả OpenAPI chính (Root Spec kết nối tất cả modules)
├── auth.yaml               # Phân hệ Xác thực & Quản lý Phiên (TV1)
├── lobby_team.yaml         # Phân hệ Sảnh (Lobby) & Đội (Group/Team) (TV2)
├── economy.yaml            # Phân hệ Khai thác Tài nguyên & Chợ/Vật phẩm (TV3)
├── combat.yaml             # Phân hệ Chiến đấu & Chiếm thành/Công thủ (TV4)
└── events.yaml             # Đặc tả các bản tin Broadcast / Server Push Events
```

---

## 2. Quy Ước Phân Chia Nhóm & File Phụ Trách

| Thành viên / Module | File phụ trách | Nhiệm vụ chính |
|---|---|---|
| **TV1: Auth & Session** | `documents/api/auth.yaml` | `REGISTER`, `LOGIN`, `LOGOUT`, quản lý token session |
| **TV2: Lobby & Team** | `documents/api/lobby_team.yaml` | Lobby: `LIST_LOBBIES`, `CREATE_LOBBY`, `JOIN_LOBBY`, `LEAVE_LOBBY`; Team: `CREATE_TEAM`, `DISBAND_TEAM`, `LIST_TEAMS`, `LIST_MEMBERS`, `REQUEST_JOIN`, `APPROVE_JOIN`, `INVITE_PLAYER`, `RESPOND_INVITE`, `LEAVE_TEAM`, `KICK_MEMBER`, `TOGGLE_READY` |
| **TV3: Economy & Resources** | `documents/api/economy.yaml` | `START_GAME`, `GET_QUESTION`, `SUBMIT_ANSWER`, `BUY_ITEM`, `GET_RESOURCES` |
| **TV4: Castle & Combat** | `documents/api/combat.yaml` | `GET_CASTLE_INFO`, `EQUIP_DEFENSE`, `ATTACK_CASTLE`, `GET_QUESTION` và `SUBMIT_ANSWER` với `scope = "castle"` |
| **Chung: Server Push Events**| `documents/api/events.yaml` | `RESOURCE_TICK`, `CASTLE_OCCUPIED`, `LOBBY_UPDATED`, `GAME_OVER`, ... |

### Mô hình và trạng thái triển khai TV2

- Số Lobby không giới hạn; mỗi Lobby chứa tối đa 8 team, mỗi team tối đa 3 thành viên.
- Người tạo Lobby là chủ Lobby, sau đó tạo team và trở thành team leader. Người chơi khác tham gia Lobby rồi tạo team hoặc gửi yêu cầu/nhận lời mời vào team.
- Mỗi thành viên tự cập nhật Ready; một team Ready khi tất cả thành viên Ready. Chỉ chủ Lobby được bắt đầu trận khi có ít nhất 2 team, không còn người chơi chưa thuộc team và tất cả team đều Ready.
- Team, trạng thái trận và sự kiện được cô lập theo Lobby. Các lệnh Lobby/team được triển khai trong server; `x-implementation-status: implemented` đánh dấu các endpoint đã có handler.

---

## 3. Cách Tự Thêm API / Lệnh Cho Riêng Mình

Mỗi thành viên khi thêm tính năng hoặc lệnh (`cmd`) mới:

1. **Mở file module của bạn** (ví dụ: `documents/api/economy.yaml`).
2. Thêm endpoint dưới dạng path ảo: `/cmd/<TÊN_LỆNH>` (ví dụ: `/cmd/BUY_ITEM`).
3. Khai báo Request body:
   - Tham chiếu tới schema chuẩn trong `openapi.yaml#/components/schemas/BaseRequest` hoặc định nghĩa cụ thể payload `data`.
4. Khai báo Response (`200`, `400`, `401`, `403`, `409`, `500`):
   - Chuẩn hóa theo `BaseResponse` với trường `status`, `msg`, `data`.
5. Đảm bảo tham chiếu trong file `openapi.yaml` chính:
   ```yaml
   paths:
     /cmd/MY_NEW_CMD:
       $ref: './my_module.yaml#/paths/~1cmd~1MY_NEW_CMD'
   ```
   *(Lưu ý cú pháp JSON Pointer: ký tự `/` trong path được escape thành `~1`)*.

---

## 4. Cách Kiểm Tra & Xem Trước Giao Diện (Swagger)

### Cách 1: Sử dụng Swagger Editor trực tuyến
1. Truy cập [https://editor.swagger.io/](https://editor.swagger.io/).
2. Sao chép nội dung hoặc tải lên file `openapi.yaml`.

### Cách 2: Sử dụng VS Code Extension
- Cài extension **OpenAPI (Swagger) Editor** hoặc **Swagger Viewer**.
- Bấm tổ hợp phím `Shift + Alt + E` hoặc `Preview Swagger` để xem tài liệu tương tác trực tiếp.
