# Work plan thành viên 4 — Công thủ lâu đài

## Bắt đầu mỗi lượt làm việc

1. Đọc file này, [CHANGELOG_MEMBER4.md](CHANGELOG_MEMBER4.md) và [DOCUMENTATION_MEMBER4.md](DOCUMENTATION_MEMBER4.md).
2. Kiểm tra branch, commit và `git status`. Đối chiếu phụ thuộc thực tế trước khi thực hiện task được giao. Mốc lập kế hoạch là branch `combat-castle`, commit `0848a99`.
3. Thực hiện đúng task được giao, chạy kiểm thử phù hợp và kiểm tra diff. Cuối mỗi lượt, kể cả khi còn điểm chặn, ghi tiến độ và kết quả xác minh vào changelog, giải thích bằng tiếng Việt trong tài liệu TV4.

## Quy định bắt buộc

- **KHÔNG SỬA CODE CỦA THÀNH VIÊN KHÁC.** Chỉ thêm file triển khai, adapter, client/UI, build/test và fixture mới thuộc TV4. Sau khi tạo, có thể tiếp tục chỉnh các file TV4 này. Giữ nguyên cả các file tích hợp dùng chung đã có, bao gồm `Makefile`, router, economy, session, code client và Raylib hiện tại. Các thay đổi do người dùng hoặc thành viên khác đang làm cũng phải được giữ nguyên.
- Mọi code TV4 có comment chi tiết bằng **tiếng Anh**, nhất là điều kiện nghiệp vụ, hợp đồng giữa module, quyền sở hữu payload, thứ tự khóa và lý do của các nhánh xử lý cạnh tranh.
- Mọi thông báo trong game do TV4 thêm, gồm `msg`, nhãn, thông báo UI, kết quả và nội dung câu hỏi hiển thị, dùng **tiếng Anh**. Giữ tên command, event, trường JSON và reason code ổn định.
- Đọc và bổ sung changelog sau mỗi lượt triển khai. Cập nhật `DOCUMENTATION_MEMBER4.md` **bằng tiếng Việt** sau mỗi lượt chạy/xác minh, giải thích những gì đã làm, vì sao, cách chạy lại, kết quả thực tế và phần còn thiếu.
- Mọi thao tác Git ở local. Không push.

## Phạm vi và mốc hiện tại

Workplan người dùng cung cấp xác định bốn tiêu chí, tổng **10 điểm**. Dùng [WORK_PLAN.md](../WORK_PLAN.md), [BUSINESS.md](../BUSINESS.md) và [API.md](../API.md) để đối chiếu chi tiết và hợp đồng hiện tại.

| Tiêu chí | Điểm | Đầu ra |
|---|---:|---|
| 21 | 3 | Chủ thành gắn tường từ kho đội, từng lớp độc lập. |
| 22 | 1 | Tra cứu cả ba thành hoặc một thành, gồm chủ, số lớp, loại tường và DEF. |
| 23 | 3 | Dùng vũ khí phá từng lớp ngoài cùng và trừ kho khi thành công. |
| 24 | 3 | Khi hết tường, các đội tranh câu. Đáp án đúng đầu tiên đổi chủ, đổi câu và đặt lịch vàng. |

- **TV1:** `server/router.c` kiểm tra token, object `data` và trận đang chạy. `server/net_helpers.c` xử lý JSON qua TCP. Router nhả khóa trước khi dispatch.
- **TV2:** `server/modules/team.c` chứa stub tại mốc lập kế hoạch. Router tham chiếu `handle_toggle_ready` nhưng chưa tìm thấy định nghĩa. Cần xác nhận link ở TV4-01. Luồng lobby chưa dùng làm điều kiện chạy kiểm thử TV4.
- **TV3:** `server/modules/economy.c` có start/reset, mỏ, shop, `Team.stock[]`, tick vàng, kết quả và chuyển tiếp scope `castle`. Start gọi `combat_prepare_castles()` trong khóa. `economy_on_castle_owner()` đổi chủ và đặt lịch vàng trong khóa của caller.
- **TV4 và client:** `server/modules/combat.c` có stub, hai handler câu hỏi trả 500. `questions.json` có sáu câu thành. Terminal có `castle_info`, Raylib có preview lâu đài; state/event gameplay chưa nối đầy đủ.
- TV4 phụ trách vòng đời và hiển thị lâu đài. Lobby, auth, DB, mỏ, mua vật phẩm, ticker chung và xếp hạng thuộc các module hiện hữu.

## Hướng tích hợp chỉ bằng file mới

- TV4-01 kiểm tra khả năng dùng một build entry riêng, dự kiến `Makefile.member4`, và các điểm mở rộng sẵn có. Lệnh chạy khi target đã được tạo có dạng `make -f Makefile.member4 test_combat`.
- Ưu tiên dùng lại header chung, chữ ký handler đã có và module TV1–TV3 khi phù hợp. Tích hợp server bằng build TV4 chọn module combat mới thay cho bản stub cũ, tránh link cả hai định nghĩa. Bài test cô lập gọi trực tiếp handler thật, dùng fixture và các hàm thay thế chỉ trong binary test. Nếu phát hiện lỗi link TV2, xác minh và ghi nhận ở TV4-01; giữ phần thay thế test ngoài bản build game chính.
- Nối UI theo từng task bằng mã Raylib/adapter mới của TV4 và build entry riêng. TV4-01 xác minh chỗ có thể tái sử dụng UI hiện tại. Nếu client hiện tại chưa có điểm gắn panel mà không sửa file cũ, dùng màn hình Raylib và entry point riêng để thử panel lâu đài. Ghi rõ phần chạy trong bản TV4 riêng và phần đã nối qua điểm mở rộng có sẵn.
- Server demo test chạy localhost, dựng sẵn đội, kho, phiên và trận, dùng handler TV4 thật và JSON qua TCP. Fixture chỉ hiện diện trong binary test/demo. Những tích hợp cần sửa code của người khác được ghi thành điểm bàn giao để chủ module xử lý.

## Luật và bất biến gameplay

- Ba lâu đài ID 1–3, chủ trung lập là `-1`. Mỗi thành khởi đầu không tường và có một câu đang mở.
- `fence` DEF 200, `wood_wall` 1000, `stone_wall` 3000, `legend_wall` 8000. `ballista` ATK 1000, `catapult` 3000, `cannon` 8000. Dùng tên item và `ItemId` hiện có của shop.
- Thành viên đang chơi của đội chủ thành gắn từng tường từ kho, tối đa 8 lớp theo `MAX_DEF_LAYERS`. Lớp mới nằm ngoài cùng và lớp đầu tiên đóng câu hỏi. Tổng DEF là tổng các lớp và dùng cho hiển thị.
- Đội đối thủ bắn với `ATK >= DEF` của lớp ngoài cùng. Thành công phá đúng một lớp và tiêu một vũ khí. Không dồn ATK dư và giữ kho nguyên nếu thất bại. Phá lớp cuối mở lại câu hiện tại, giữ chủ và lịch vàng.
- Chủ hiện tại không được tự bắn hoặc thi câu chiếm thành mình giữ. Đội phá lớp cuối không được ưu tiên. Trả lời sai giữ nguyên trạng thái, không áp dụng phạt của mỏ.
- Đội được server chấp nhận đáp án đúng đầu tiên chiếm thành. Đổi sang nội dung câu khác và vô hiệu hóa ID cũ trong cùng vùng khóa. Thành vừa đổi chủ vẫn có DEF 0; đối thủ có thể lấy câu mới ngay.
- Mỗi thành có chủ cộng 5 vàng mỗi 30 giây. TV4 gọi `economy_on_castle_owner(castle_id, team_id)` khi đổi chủ để đặt mốc đầu cho chủ mới. Gắn hoặc phá tường giữ lịch vàng.
- Kiểm tra session, thành viên đội, trạng thái trận, hạn trận và quyền cùng với thao tác lên thành/kho dưới `state_mutex`. Tạo snapshot dưới khóa, nhả khóa trước khi gửi qua mạng. Kiểm tra `end_time` ngay cả khi ticker chưa cập nhật `is_running`.

## Protocol TV4

Request `{"cmd":"...","token":"...","data":{...}}`; response `{"status":200,"msg":"...","data":{...}}`; event `{"event":"...","payload":{...}}`. Frame JSON kết thúc bằng CRLF. TV4 lấy đội từ session và tra trên server. ID thành, đáp án và revision được kiểm tra là số nguyên trong khoảng hợp lệ trước khi sử dụng.

| Command | Request data | Response data thành công |
|---|---|---|
| `GET_CASTLE_INFO` | `{}` hoặc `{"castle_id":1}` | `{"castles":[...]}`, luôn dùng mảng. |
| `EQUIP_DEFENSE` | `{"castle_id":1,"item":"stone_wall","expected_revision":4}` | `castle` và `stock_remaining` của vật phẩm. |
| `ATTACK_CASTLE` | `{"castle_id":1,"item":"catapult","expected_revision":5}` | `castle`, `destroyed_layer`, `stock_remaining`. |
| `GET_QUESTION` | `{"scope":"castle","castle_id":1}` | `scope`, `castle_id`, `question_id`, `prompt`, `choices` (4 lựa chọn). |
| `SUBMIT_ANSWER` | `{"scope":"castle","castle_id":1,"question_id":"castle:1:42","answer":2}` | Sai hợp lệ trả `correct:false,captured:false`. Đúng trả `correct:true,captured:true` kèm `castle`. |

Snapshot `castle` gồm `castle_id`, `owner_team_id`, `owner_name`, `def_total`, `def_layer_count`, `def_layers` (ngoài vào trong, mỗi lớp có `item` và `def`), `question_open`, `revision`. Revision tăng sau mỗi thay đổi công khai và client so sánh revision khi nhận snapshot đến trễ. Cần tránh va chạm revision giữa các trận trong cùng phiên server để request cũ không khớp state mới.

`question_id` nhận dạng một lượt mở ở đúng thành. Khi phá lớp cuối, mở lại cùng nội dung với ID mới. Sau khi chiếm, thay nội dung và ID. ID lượt mở không dùng lại trong cùng phiên server, kể cả sang trận mới. Ngân hàng cần ít nhất hai nội dung câu khác nhau. Theo dõi request đang chờ ở client để phân biệt response câu mỏ và câu thành, phù hợp envelope hiện có.

- `CASTLE_UPDATED` khi gắn/phá, gồm `action` (`equip` hoặc `attack`), `actor_team_id`, `item`, `castle`.
- `CASTLE_OCCUPIED` khi đổi chủ, gồm `previous_owner_team_id` và `castle`. Client có thể đồng bộ lại qua `GET_CASTLE_INFO`. Kho chỉ trả riêng cho người thao tác. Event không công khai kho, nội dung câu hay đáp án.
- `400` với `INVALID_FIELD` và `field` khi sai kiểu, ngoài khoảng hoặc sai nhóm item. Router xử lý `401` với token lỗi và giữ hành vi ngoài trận của router. Handler dùng `403` cho quyền đội/chủ thành không phù hợp; chốt các reason quyền cụ thể ở TV4-01. `500` dành cho lỗi nội bộ, ví dụ dữ liệu câu hỏi không hợp lệ.
- `409` với `STALE_CASTLE`, `STALE_QUESTION`, `CASTLE_DEFENDED`, `NO_DEFENSE`, `OUT_OF_STOCK`, `DEFENSE_LIMIT`, `INSUFFICIENT_ATK`. Với thao tác hợp lệ về quyền nhưng revision cũ, trả `STALE_CASTLE` trước các lỗi dựa trên lớp hoặc kho. Chốt đầy đủ thứ tự kiểm tra trong TV4-01.
- `data.reason` điều khiển UI, `msg` hiển thị tiếng Anh. Ví dụ `INSUFFICIENT_ATK` trả `castle_id`, `item`, `attack`, `outer_layer_def` và thông báo `Your weapon is too weak to destroy the outer wall.`

## Tình huống biên và nghiệm thu

| Nhóm | Ca cần xác minh |
|---|---|
| Dữ liệu và quyền | ID 0/4/số lẻ/chuỗi, answer ngoài 0–3, item sai nhóm, đội giả, session ngoài trận, thành viên rời đội, chủ tự bắn/tự trả lời. |
| Gắn và bắn | Lớp thứ 8/9, kho còn 0 hoặc một món cuối, bắn không tường, ATK thấp/bằng/cao hơn DEF, luôn chọn lớp ngoài và giữ kho khi lỗi. Hai lệnh trên cùng revision chỉ một lệnh áp dụng. Hai thao tác tiêu món cuối ở hai thành không làm kho âm. |
| Tranh chiếm | Gắn lớp đầu đối đầu nộp đúng, hai đội nộp đúng cùng ID, nộp sai, ID khác thành, ID cũ sau khi mở lại hoặc sang trận mới. Chỉ phát một event khi một đội chiếm thành. |
| Clock và khởi tạo | Chiếm sát tick vàng hoặc sát hạn trận, đổi chủ đặt lịch mới, gắn/phá giữ lịch, hết hạn dù ticker chưa chạy, dữ liệu câu hỏi thiếu/hỏng/thiếu lựa chọn/không có hai nội dung khác nhau. Không công bố trận TV4 đã sẵn sàng nếu chuẩn bị câu thất bại. Nếu điểm gọi start có sẵn không truyền được lỗi, xác minh adapter preflight hoặc ghi điểm bàn giao. |
| Mạng và UI | Response/event đến trái thứ tự, mất kết nối sau khi cập nhật, client đồng bộ lại thành/kho trước khi thử lại, hai cửa sổ nhìn thấy chủ và tường nhất quán. |

Test lỗi phải kiểm tra status/reason và state sau thao tác, gồm kho, chủ, lớp, revision, lịch vàng và việc không gửi event thành công. Dùng test case tích hợp TV3 thật để xác minh lịch vàng; đặt deadline đến hạn trong fixture để không phải chờ 30 giây. Kiểm thử hồi quy scope `mine` và `BUY_ITEM`.

## Thứ tự thực hiện theo từng lượt

| Task | Công việc và điều kiện xong |
|---|---|
| **TV4-01** | Kiểm tra baseline build và công cụ, xác minh điểm chặn TV2, chốt protocol/reason/quyền, chọn build entry bổ sung, tạo khung `test_combat` với fixture, xác nhận hướng nối UI chỉ bằng file mới. |
| **TV4-02** | Dữ liệu item/lớp, ngân hàng câu, reset/chuẩn bị thành, snapshot và radar. Panel Raylib mở từng thành và hiển thị snapshot thật. Test ba thành trung lập, thứ tự lớp và payload không lộ đáp án. |
| **TV4-03A** | Gắn tường, lỗi, tiêu kho nguyên tử và event. UI chọn tường; test giới hạn, lớp ngoài và tranh món cuối. |
| **TV4-03B** | Bắn lớp ngoài, lỗi, revision và event. UI chọn vũ khí, hiển thị ATK/DEF, cập nhật kho/tường. Test bắn yếu, bằng ngưỡng, phá lớp cuối, đụng revision. |
| **TV4-04A** | Mở/đóng/lấy câu, ID lượt mở và panel bốn lựa chọn. Test hết lớp, thành còn tường, chủ hiện tại và ID bị vô hiệu. |
| **TV4-04B** | Nộp câu, tranh chiếm, đổi câu và lịch vàng, event và phản hồi UI. Thêm `test_combat_economy` dùng TV3 thật với đội/session dựng sẵn. |
| **TV4-05** | Rà soát terminal và Raylib, đồng bộ hai client, làm mới sau sự cố mạng và tránh áp dụng snapshot cũ. |
| **TV4-06** | Chạy regression và demo nhiều đội. Kịch bản chiếm → xây → bắn yếu → phá từng lớp → tranh câu → đổi chủ → nhận vàng. Ghi rõ kết quả test cô lập, tích hợp TV3 và demo game đầy đủ khi lobby sẵn sàng. |

Mỗi lượt chỉ làm task được giao. TV4-02 đến 04B bổ sung ca kiểm thử ngay trong lượt tương ứng. Sau khi xác minh, cập nhật hai tài liệu theo dõi trước khi kết thúc.
