# Tài liệu triển khai — Thành viên 4

Tài liệu này viết bằng tiếng Việt để giải thích những gì thực sự đã triển khai, lý do chọn cách làm và cách xác minh lại. Đọc cùng [kế hoạch TV4](WORK_PLAN_MEMBER4.md) và [nhật ký thay đổi](CHANGELOG_MEMBER4.md).

## 2026-11-22 — TV4-04B · Nộp đáp án và tranh chiếm thành

Triển khai trên branch `combat-castle`, commit cơ sở `0848a99`, trong các file của TV4. Đường gọi của game là `SUBMIT_ANSWER` → economy TV3 → handler TV4 khi `scope:"castle"`.

- Handler kiểm tra theo thứ tự `data`, `scope`, `castle_id`, `question_id` và `answer` (số nguyên 0–3). ID đúng cú pháp nhưng khác lượt hoặc khác thành trả `409 STALE_QUESTION` sau khi kiểm tra điều kiện trận, quyền và tường. Đáp án sai hợp lệ trả `200` với `correct:false,captured:false` và giữ lượt hiện tại để người chơi thử lại.
- Server chấm dưới cùng `state_mutex` dùng cho gắn tường, bắn và ticker. Lệnh đúng đầu tiên dựng response cùng event trước khi gọi `economy_on_castle_owner()`, đổi câu và tăng revision. ID cũ mất hiệu lực trong cùng vùng khóa. Thành vẫn có DEF 0, đối thủ có thể lấy câu mới ngay, và mốc vàng đầu của chủ mới là thời điểm chiếm cộng 30 giây.
- Sau khi nhả khóa, response đúng trả `correct:true,captured:true,castle`. Event `CASTLE_OCCUPIED` gửi `previous_owner_team_id` và snapshot công khai `castle`. Radar nhận snapshot từ cả response lẫn event theo revision. Người chơi chọn A–D rồi bấm `Submit answer`. Đáp án sai giữ panel để thử lại, còn đổi lượt hoặc đổi chủ ẩn các lựa chọn cũ.

### Chạy lại và kết quả

```powershell
gmake -f Makefile.member4 test_combat "CFLAGS=-g -O2 -Wall -Wextra -Werror"
```

```bash
make -f Makefile.member4 test_combat test_combat_economy radar_demo castle_radar CFLAGS="-g -Wall -Wextra -Werror"
# Terminal 1, bắt đầu với ba thành trung lập
./bin/member4/radar_demo 8894
# Terminal 2
./bin/member4/castle_radar 8894
# Terminal 3
./bin/member4/castle_radar 8894 --red
```

- Mở cùng một thành ở Blue Team và Red Team. Bấm `Open question` rồi chọn và nộp đáp án. Đội trả lời đúng trước trở thành chủ. Cửa sổ đội kia cập nhật chủ qua event và có thể mở đề mới ngay. Demo mặc định dùng Blue Team. `--red` chọn Red Team bằng token fixture riêng trên localhost.
- `test_combat` qua trên MinGW và WSL với `-Werror`. Các ca bao gồm đáp án sai, ID lỗi, ID khác thành, ID từ lượt hoặc trận cũ, deadline, chủ tự trả lời, hai đội cùng trả lời đúng và gắn lớp đầu đồng thời với nộp đáp án đúng. Mỗi ca tranh chỉ có một lệnh áp dụng.
- `test_combat_economy` qua trên WSL với module và ticker thật của TV3. Fixture xác nhận lần đổi chủ thay mốc vàng đã đến hạn, gắn/phá tường giữ mốc, và khi đặt mốc mới đến hạn thì chỉ chủ mới được cộng 5 vàng. Hai luồng `scope:"mine"` và `BUY_ITEM` cũng qua kiểm thử hồi quy.
- Kiểm thử TCP qua hai đội xác nhận đáp án sai giữ lượt, đáp án cũ bị từ chối, hai đội nhận cùng event chiếm thành, và đối thủ có thể lấy câu mới rồi chiếm lại. Trong Xvfb, đã nộp sai rồi nộp đúng qua Raylib và kiểm tra thông báo cùng tên chủ mới.
- `server_member4` với SQLite cục bộ đã tới bước link trên WSL và còn thiếu định nghĩa `handle_toggle_ready` của TV2. Việc xác minh qua lobby thật phụ thuộc vào symbol này.

## 2026-11-22 — TV4-04A · Lượt mở và câu hỏi lâu đài

Triển khai trên branch `combat-castle`, commit cơ sở `0848a99`. Bản tích hợp dùng đường chuyển tiếp `GET_QUESTION` với `scope:"castle"` của economy. Demo TCP gọi cùng handler qua fixture TV4.

- ID có dạng `castle:<castle_id>:<revision>` khi thành không có tường. Khởi tạo trận cấp revision mới cho cả ba thành. Gắn lớp đầu đóng câu và vô hiệu hóa ID đang mở. Phá lớp cuối tăng revision, mở lại cùng nội dung với ID mới. Do revision tăng xuyên các trận trong cùng tiến trình, trận mới cũng có ID mới. Khi đổi chủ ở TV4-04B, cần đổi câu và tăng revision trước khi công bố snapshot.
- Handler kiểm tra `data`, `scope`, `castle_id`, sau đó kiểm tra trận, deadline, phiên và roster dưới `state_mutex`. Chủ thành nhận `403 OWN_CASTLE`. Đối thủ nhận `409 CASTLE_DEFENDED` nếu còn tường. Khi thành mở nhưng dữ liệu câu chưa sẵn sàng, handler trả `500 CASTLE_UNAVAILABLE`. Thành mở và đủ quyền trả riêng `scope`, `castle_id`, `question_id`, `prompt` và bốn `choices`. Lấy câu giữ nguyên trạng thái thành và gửi response sau khi nhả khóa.
- Radar dùng lệnh đang chờ, scope, ID thành và revision để ghép phản hồi với snapshot đang xem. Khi nhận snapshot mới hơn, panel ẩn câu của lượt cũ, kể cả khi thành đã mở lại. Bốn phương án A–D hiện ở chế độ chỉ đọc. Gửi và chấm đáp án thuộc TV4-04B.

### Chạy lại và kết quả

```powershell
gmake -f Makefile.member4 test_combat "CFLAGS=-g -O2 -Wall -Wextra -Werror"
```

```bash
make -f Makefile.member4 test_combat radar_demo castle_radar CFLAGS="-g -Wall -Wextra -Werror"
# Terminal 1
./bin/member4/radar_demo 8894 --defended
# Terminal 2, với màn hình Raylib khả dụng
./bin/member4/castle_radar 8894
```

- Chọn `Castle 3`, dùng Catapult phá tường đá và Ballista phá tường gỗ. Khi thành báo `Question open`, bấm `Open question` để xem đề và bốn phương án. Có thể chạy demo bỏ `--defended` để lấy câu ngay ở thành trung lập.
- Bộ test C qua trên MinGW và WSL với `-Werror`. Test xác nhận lấy lại cùng lượt trả cùng ID, chủ thành và người chơi sai quyền bị từ chối, thành còn một lớp vẫn đóng, phá lớp cuối đổi ID và giữ nguyên nội dung, còn trận mới cấp ID mới.
- Kiểm thử TCP qua hai kết nối xác nhận chỉ lấy câu khi hết tường, hai lượt đọc cùng một lần mở trả cùng ID, và payload công khai từ event phá tường không chứa ID hoặc nội dung câu. Đã kiểm tra cửa sổ Raylib trong Xvfb hiển thị đúng đề và bốn phương án sau khi bấm `Open question`.
- Build `server_member4` với SQLite trong thư mục build tới bước link, còn thiếu `handle_toggle_ready` của TV2.

## 2026-11-21 — TV4-03B · Bắn phá lớp ngoài cùng

Triển khai trên branch `combat-castle`, commit cơ sở `0848a99`. Phần bắn dùng route `ATTACK_CASTLE` đã có và được nối vào radar cùng demo TCP riêng của TV4.

### Xử lý lệnh bắn

- Request gửi `castle_id`, tên vũ khí `item` và `expected_revision` lấy từ snapshot. Handler kiểm tra dữ liệu theo thứ tự `data`, `castle_id`, `item`, `expected_revision`. Dưới `state_mutex`, server kiểm tra trận, hạn trận, roster và quyền trước khi xét lần lượt `STALE_CASTLE`, `NO_DEFENSE`, `OUT_OF_STOCK` và `INSUFFICIENT_ATK`. Lỗi bắn yếu trả thêm `castle_id`, `item`, `attack` và `outer_layer_def` để client biết ngưỡng cần đạt.
- Server so ATK với DEF của lớp ngoài cùng. Khi ATK đạt ngưỡng, server dựng payload từ trạng thái dự kiến rồi xóa đúng một lớp, trừ một vũ khí và tăng revision trong cùng vùng khóa. Phá lớp cuối chuyển `question_open` thành `true` và giữ nguyên chủ, nội dung câu đang lưu và lịch vàng. ID lượt mở và handler lấy câu thuộc TV4-04A.
- Sau khi nhả khóa, response `200` gửi riêng `castle`, `destroyed_layer` và `stock_remaining`. Event `CASTLE_UPDATED` có `action:attack`, `actor_team_id`, `item` và snapshot công khai `castle`. Radar áp dụng snapshot theo revision. Người bắn thấy tên lớp vừa phá và số vũ khí còn lại từ response của mình.

### Chạy lại và kết quả

```powershell
gmake -f Makefile.member4 test_combat "CFLAGS=-g -O2 -Wall -Wextra -Werror"
```

```bash
make -f Makefile.member4 test_combat radar_demo castle_radar CFLAGS="-g -Wall -Wextra -Werror"
# Terminal 1
./bin/member4/radar_demo 8894 --defended
# Terminal 2, với màn hình Raylib khả dụng
./bin/member4/castle_radar 8894
```

- Demo giữ các tình huống gắn tường ở thành 1 và 2. Thành 3 thuộc Red Team, có tường đá DEF 3000 ở ngoài và tường gỗ DEF 1000 ở trong. Chọn `Castle 3`, dùng `Ballista` rồi bấm `Attack outer wall` để xem lỗi bắn yếu. Dùng `Catapult` phá tường đá, rồi dùng lại `Ballista` phá tường gỗ. Mỗi lần bắn trúng hiển thị số vũ khí còn lại. Có thể mở thêm cửa sổ radar để xem tường cập nhật qua event.
- Bộ test C qua trên MinGW và WSL với `-Werror`. Các ca kiểm tra trường sai, quyền, hạn trận, thứ tự lỗi, ATK yếu/bằng/cao hơn DEF, giữ kho khi bị từ chối, mở lại câu sau lớp cuối và hai lệnh tranh cùng revision. Test xác nhận chủ thành, câu đang lưu và lịch vàng được giữ nguyên.
- Kiểm thử TCP qua hai kết nối xác nhận lỗi bắn yếu, response riêng có kho và lớp bị phá, hai kết nối nhận cùng event công khai, và revision cũ bị từ chối. Trong Xvfb, đã chọn vũ khí và bấm bắn thật qua Raylib theo chuỗi Ballista → Catapult → Ballista. Lệnh cuối gửi revision mới. Cửa sổ hiển thị Red Team, DEF 0, `Question open` và kho Ballista còn 0.
- Build `server_member4` trên WSL tới bước link khi dùng SQLite đã giải nén trong thư mục build. Bản game đầy đủ vẫn phụ thuộc vào định nghĩa `handle_toggle_ready` của TV2.

## 2026-11-21 — TV4-03A · Gắn tường phòng thủ

Triển khai trên branch `combat-castle`, commit cơ sở `0848a99`. Thay đổi nằm trong module combat, radar và kiểm thử riêng của TV4. Build riêng tiếp tục sử dụng router, các helper mạng và widget qua giao diện hiện có.

### Luồng gắn tường

- Gửi `EQUIP_DEFENSE` với `data` gồm `castle_id`, tên `item` trong nhóm tường và `expected_revision` lấy từ snapshot. Handler kiểm tra thứ tự `data` → `castle_id` → `item` → `expected_revision` và trả `400 INVALID_FIELD` kèm `field` khi dữ liệu sai. Dưới `state_mutex`, handler kiểm tra trận, hạn trận, roster và chủ thành rồi kiểm tra lần lượt `STALE_CASTLE`, `DEFENSE_LIMIT`, `OUT_OF_STOCK`.
- Khi thành công, server tính snapshot mới và dựng hai payload trong vùng khóa trước khi ghi state. Cách này giữ nguyên kho và lâu đài nếu việc dựng payload thất bại. Tường mới nằm ngoài cùng. Lớp đầu tiên chuyển `question_open` thành `false`, giữ câu đang lưu và lịch vàng. Server tăng revision và trừ một món từ kho trong cùng vùng khóa.
- Sau khi nhả khóa, response `200` trả `castle` và `stock_remaining` cho người gửi. Event `CASTLE_UPDATED` trả `action:equip`, `actor_team_id`, `item` và snapshot công khai `castle` cho các kết nối đã xác thực. Radar đọc revision trên cả response lẫn event để giữ snapshot mới nhất, đồng thời hiển thị số lượng còn lại từ response riêng.

### Chạy lại và kết quả

```powershell
gmake -f Makefile.member4 test_combat "CFLAGS=-g -Wall -Wextra -Werror"
```

```bash
make -f Makefile.member4 test_combat radar_demo castle_radar CFLAGS="-g -Wall -Wextra -Werror"
# Terminal 1
./bin/member4/radar_demo 8894 --defended
# Terminal 2, với màn hình Raylib khả dụng
./bin/member4/castle_radar 8894
```

- Demo `--defended` cho Blue Team giữ thành 1 đang trống và thành 2 đã có ba lớp. Chọn `Castle 1`, chọn `Wood wall` rồi bấm `Equip wall`. Sau lần đầu, DEF là 1000, câu hỏi đóng và kho còn một tường gỗ. Bấm lần nữa để thấy DEF 2000 và kho còn 0. Có thể mở thêm cửa sổ radar cùng cổng để xem snapshot qua event. Demo dùng đội và token dựng sẵn trên localhost.
- Bộ test C đã qua trên MinGW và WSL với `-Werror`. Các ca xác minh trường sai, vi phạm quyền, hết giờ, lớp 8/9, thứ tự lớp, revision cũ, kho trống, giữ câu và lịch vàng, cùng hai phiên tranh một món cuối ở hai thành. Ca thành công so sánh snapshot trong response và event. Ca từ chối kiểm tra state sau lệnh và xác nhận không phát event.
- Kiểm tra TCP qua hai kết nối đã nhận cùng event công khai, xác minh kho chỉ có trong response và truy vấn lại đúng snapshot sau các lệnh lỗi. Trong Xvfb, đã bấm chọn tường gỗ và gắn hai lần qua Raylib. Lần thứ hai gửi revision mới, và một kết nối TCP khác đọc được hai lớp, DEF 2000 và câu đã đóng.
- Build `server_member4` trên WSL vẫn dừng ở bước link với `undefined reference to handle_toggle_ready`. Việc chạy qua lobby thật còn phụ thuộc vào symbol của TV2. Bắn lớp ngoài thuộc TV4-03B, còn ID lượt mở và handler lấy câu thuộc TV4-04A.

## 2026-11-21 — TV4-02 · Toán cơ bản và radar lâu đài

Triển khai trên branch `combat-castle`, commit cơ sở `0848a99`. Toàn bộ code mới thuộc TV4. Bản build riêng dùng `server/member4/combat.c` thay cho stub `server/modules/combat.c` qua các chữ ký có sẵn. `Makefile.member4` và `tests/member4/test_combat.c` được mở rộng từ lượt trước.

### Dữ liệu và xử lý server

- `server/member4/castle_questions.json` gồm tám câu tiếng Anh về cộng, trừ, nhân, chia, phân số, phần trăm, thứ tự phép tính và chu vi. Mỗi câu có bốn lựa chọn và chỉ số đáp án `0..3`. Bank mỏ trong `questions.json` tiếp tục thuộc TV3.
- Hàm nạp bank kiểm tra trước khi server mở cổng. Thiếu file, JSON lỗi, thiếu lựa chọn, chỉ số đáp án sai hoặc câu trùng đều làm preflight thất bại. Bản demo và entry point `server/member4/main.c` cùng dùng bước này. Khi TV3 gọi `combat_prepare_castles()` dưới `state_mutex`, module chỉ dùng bank đã nạp vào bộ nhớ và luân phiên chọn câu. Thành mới trung lập, DEF bằng 0, chưa có lịch vàng và có câu đang mở. Revision là số nguyên dương tăng xuyên qua các lần khởi tạo trong cùng tiến trình. Chỉ số câu nội bộ là index của bank. ID lượt mở gửi cho client thuộc TV4-04A.
- `GET_CASTLE_INFO` dùng `data:{}` để lấy cả ba thành, hoặc `data:{"castle_id":2}` để lấy một thành. Cả hai đều trả mảng `data.castles`. Handler kiểm tra ID, hạn trận và tư cách thành viên theo hợp đồng TV4-01. Snapshot được dựng trong khóa và gửi sau khi nhả khóa. Lớp phòng thủ được lưu từ trong ra ngoài trong `Castle`, rồi đảo thứ tự khi gửi. Payload chỉ chứa các trường snapshot công khai trong work plan.

### Chạy kiểm thử và radar

Chạy lệnh từ thư mục gốc dự án. Test C không cần Raylib hay SQLite.

```powershell
gmake -f Makefile.member4 test_combat "CFLAGS=-g -Wall -Wextra -Werror"
```

```bash
# Linux, WSL hoặc macOS có Raylib
make -f Makefile.member4 test_combat radar_demo castle_radar

# Terminal 1
./bin/member4/radar_demo 8894 --defended

# Terminal 2
./bin/member4/castle_radar 8894
```

`Makefile.member4` dùng thông tin Raylib từ `pkg-config` nếu có. Trên Linux x86_64, gồm WSL trên máy này, `make` tự tìm bản Raylib 5.5 đã giải nén trong `bin/member4/deps/raylib-5.5_linux_amd64`. Nếu dùng thư mục khác, truyền `RAYLIB_CFLAGS` và `RAYLIB_LIBS` vào `make`. [Bản phát hành Raylib 5.5](https://github.com/raysan5/raylib/releases/tag/5.5)

```bash
# Ví dụ chỉ định Raylib 5.5 từ thư mục riêng trên WSL
raylib_dir=/path/to/raylib-5.5_linux_amd64
make -f Makefile.member4 radar_demo castle_radar \
  RAYLIB_CFLAGS="-I$raylib_dir/include" RAYLIB_LIBS="$raylib_dir/lib/libraylib.a" \
  LDLIBS='-ldl -lrt'
```

Radar lấy snapshot ba thành khi mở và khi bấm `Refresh all`. Bấm `Castle 1`, `Castle 2` hoặc `Castle 3` sẽ gửi lệnh truy vấn thành tương ứng. Với `--defended`, thành 2 thuộc `Blue Team` và có DEF 4200 với ba lớp ngoài vào trong là `fence`, `wood_wall`, `stone_wall`. Bỏ `--defended` để quan sát cả ba thành trung lập. Demo lắng nghe ở `127.0.0.1` và dùng token riêng của fixture. Cửa sổ dùng client TCP và widget Raylib có sẵn. Luồng nhận sao chép và kiểm tra dữ liệu, còn luồng giao diện đọc snapshot qua khóa.

### Kết quả và bàn giao

- MinGW và WSL chạy `test_combat` thành công với `-Werror`. Test kiểm tra bảng vật phẩm, bank hợp lệ và bank hỏng, ba thành trung lập, reset, revision qua hai trận, thứ tự lớp, schema công khai, ID lỗi, hạn trận và quyền theo roster. Cùng bộ test chạy qua trên WSL với AddressSanitizer và UndefinedBehaviorSanitizer khi đặt `ASAN_OPTIONS=handle_segv=0`. Lần chạy với trình xử lý SIGSEGV mặc định của AddressSanitizer lặp `DEADLYSIGNAL` trong môi trường WSL.
- Demo thoát trước khi lắng nghe khi chạy ở thư mục thiếu bank. Kiểm thử TCP xác minh hai kết nối đồng thời, CRLF bị chia giữa hai lần gửi, hai request trong cùng lần gửi, truy vấn hợp lệ, ID lỗi và token sai. Trên màn hình thử nghiệm Xvfb, đã bấm từng thành và `Refresh all`, xác nhận đúng `castle_id` đi qua TCP, xem ảnh radar hiển thị DEF 4200 của thành 2 rồi đóng cửa sổ bình thường.
- `make -f Makefile.member4 server_member4` đã biên dịch các nguồn trên WSL với SQLite và tới bước link. Router vẫn báo `undefined reference to handle_toggle_ready`. TV2 cần cung cấp symbol để chạy bản game đầy đủ và kiểm tra luồng `START_GAME` thật. Demo chạy bằng fixture riêng trong lúc chờ lobby.
- TV4-03A triển khai `EQUIP_DEFENSE`, tiêu kho dưới khóa, đóng câu khi gắn lớp đầu, tăng revision và phát event. Lấy và chấm câu để chiếm thành lần lượt thuộc TV4-04A và TV4-04B.

## 2026-11-21 — TV4-01 · Xác minh baseline và tạo khung kiểm thử

Mốc xác minh là branch `combat-castle`, commit `0848a99`. TV4-01 thêm build riêng và kiểm thử khởi tạo. Module combat gốc vẫn là stub, vì vậy lượt này chỉ xác minh các điểm tích hợp và hợp đồng cho phần triển khai sau.

### Kết quả build và cách chạy lại

- Windows có MinGW GCC 13.2.0 và GNU Make 4.4.1 dưới tên `gmake`. `gmake server` dừng ở `sys/socket.h`, còn `gmake client` dừng ở `raylib.h`. Makefile gốc còn dùng `uname` và `mkdir -p`. WSL trả `E_ACCESSDENIED` trong phiên này và Docker Linux engine chưa chạy, nên build đầy đủ trên POSIX và phần Raylib chưa được xác minh.
- `server/router.c` và `server/modules/team.c` biên dịch được riêng với header tương thích MinGW của test. `nm` báo `U handle_toggle_ready` trong object router và không có định nghĩa trong object team. Phép link cô lập hai object báo `undefined reference to handle_toggle_ready`. Đây là việc bàn giao TV2 trước khi link server đầy đủ có router.
- `Makefile.member4` build `test_combat` trong `bin/member4`, dùng cJSON sẵn có và module combat qua `COMBAT_SRC`. Hiện biến này trỏ vào stub để xác minh đường gọi, sau đó có thể trỏ vào file TV4 mới. Khung test thay `g_game_state` và `send_response` trong binary test. Header tương thích lấy `INET_ADDRSTRLEN` từ bộ header Windows của MinGW và chỉ xuất hiện trong include path của test trên Windows.
- Fixture dựng hai đội có ID khác chỉ số mảng, thành viên khớp với phiên đang chơi và kho có tường/vũ khí. Fixture gọi `combat_prepare_castles()` dưới `state_mutex` như TV3, rồi kiểm tra cả ba thành trung lập, không tường, có ID câu và chưa có lịch vàng. Lời gọi trực tiếp `handle_castle_question()` kiểm tra đúng phiên nhận phản hồi, chỉ gửi một lần và đã nhả khóa. Fixture giải phóng `data` theo quyền sở hữu của `send_response`. Câu hỏi hiện vẫn trả 500 từ stub, nên ca này chưa kiểm tra status, payload hay nghiệp vụ hỏi đáp.

```bash
# Linux/macOS, từ thư mục gốc của dự án
make -f Makefile.member4 test_combat
```

```powershell
# Windows với MinGW GCC và GNU Make
gmake -f Makefile.member4 test_combat "CFLAGS=-g -Wall -Wextra -Werror"

# Xác minh lại symbol TV2 bằng các object riêng sau khi đã chạy target test.
gcc -Itests/member4/compat/windows -pthread -c server/router.c -o bin/member4/baseline_router.o
gcc -Itests/member4/compat/windows -pthread -c server/modules/team.c -o bin/member4/baseline_team.o
nm -A bin/member4/baseline_router.o bin/member4/baseline_team.o | Select-String handle_toggle_ready
```

Target test đã chạy thành công trên Windows với `-Werror` và in `Combat fixture and handler smoke test passed.`

### Quyền và thứ tự kiểm tra của handler TV4

Giữ nguyên command, envelope, trường JSON và event trong [kế hoạch TV4](WORK_PLAN_MEMBER4.md#protocol-tv4). Các giá trị bên dưới là hợp đồng để triển khai và kiểm thử từ TV4-02.

1. Router giữ quyền từ chối token lỗi (`401`), trận chưa chạy (`400`), hoặc `data` không phải object (`400`). Khi đã tới handler, kiểm tra dữ liệu theo thứ tự `data`, `scope` nếu là câu hỏi, `castle_id`, rồi `item` → `expected_revision` hoặc `question_id` → `answer` tùy lệnh. Trả `400 INVALID_FIELD` kèm `data.field` của lỗi đầu tiên. Chỉ `GET_CASTLE_INFO` cho phép bỏ `castle_id`. Chấp nhận số nguyên hữu hạn trong khoảng quy định, kể cả `answer` bằng 0. Client gửi `scope` đúng chữ thường `castle` cho hai lệnh câu hỏi.
2. Giữ `state_mutex` để kiểm tra `is_running` rồi `end_time`. Nếu handler nhận lệnh sau khi router đã nhả khóa mà trận vừa dừng, trả `400 MATCH_NOT_RUNNING`. Nếu trận vẫn đánh dấu đang chạy nhưng đã tới hạn (`now >= end_time`), trả `400 MATCH_ENDED`.
3. Cả năm lệnh yêu cầu `STATE_IN_GAME` (`403 PLAYER_NOT_IN_GAME`) và phiên thuộc một đội tồn tại, có username trong danh sách thành viên (`403 NOT_TEAM_MEMBER`). Mọi thành viên hợp lệ được xem thông tin. Gắn tường yêu cầu đội đang sở hữu thành (`403 NOT_CASTLE_OWNER`). Tấn công, lấy câu và nộp câu từ chính đội sở hữu thành trả `403 OWN_CASTLE`. Quyền đội dựa vào phiên và danh sách thành viên trên server.
4. Với lệnh gắn hoặc bắn, kiểm tra `expected_revision` trước các điều kiện phụ thuộc lớp và kho. Revision khác snapshot hiện tại trả `409 STALE_CASTLE`. Gắn tường kiểm tra `DEFENSE_LIMIT` rồi `OUT_OF_STOCK`. Bắn kiểm tra `NO_DEFENSE` rồi `OUT_OF_STOCK` rồi `INSUFFICIENT_ATK`. Các lỗi này đều trả `409`.
5. Với câu hỏi, còn tường trả `409 CASTLE_DEFENDED`. Khi thành đã mở mà dữ liệu câu chưa sẵn sàng, trả `500 CASTLE_UNAVAILABLE`. Khi nộp câu đã mở, một `question_id` đúng cú pháp nhưng khác lượt đang mở, kể cả khác thành, trả `409 STALE_QUESTION`. Chỉ chấm sau khi ID khớp. Đáp án sai hợp lệ trả `200` với `correct:false` và `captured:false`. Các lỗi nội bộ khác trong handler dùng `500 INTERNAL_ERROR`.

`revision` dùng số nguyên dương tới `9007199254740991` để biểu diễn chính xác qua cJSON và JSON, tăng qua lần đổi trạng thái và khởi tạo thành mới trong cùng tiến trình server. `question_id` dùng chuỗi `castle:<castle_id>:<lượt_mở>`, với thành từ 1 đến 3 và lượt mở là số nguyên dương dạng thập phân không có số 0 ở đầu, cùng giới hạn trên. Cấp lượt mở mới khi khởi tạo, khi phá lớp cuối và khi đổi chủ. Thành trung lập dùng `owner_team_id:-1` và `owner_name:""` để UI hiển thị `Neutral`. `CASTLE_UPDATED` và `CASTLE_OCCUPIED` dùng snapshot công khai, còn kho chỉ xuất hiện trong response riêng của người thao tác.

Kiểm tra quyền, revision, kho và cập nhật thành trong cùng vùng khóa. Tạo snapshot dưới khóa rồi nhả khóa trước khi truyền. `send_response` và `broadcast_all` đều nhận quyền sở hữu đối với payload được truyền vào, nên response và event cần các cây JSON riêng. `economy_on_castle_owner()` đã đổi chủ và đặt lịch vàng, caller giữ `state_mutex` khi gọi.

### Hướng tích hợp ở lượt sau

- Server TV4 sẽ dùng build entry riêng để chọn file triển khai TV4 mới thay cho `server/modules/combat.c`, giữ các chữ ký trong `combat.h` để router và economy gọi trực tiếp. Dữ liệu revision và lượt mở có thể đặt trong module TV4 vì struct `Castle` dùng chung chưa có các trường đó. `combat_prepare_castles()` trả `void` và TV3 công bố trận ngay sau khi gọi. Khâu chuẩn bị chỉ có thể chặn công bố trận nếu có preflight trước khi vào luồng start hoặc nếu TV3 bổ sung cách nhận lỗi từ hàm chuẩn bị. TV4-02 sẽ đối chiếu phương án này khi thêm ngân hàng câu.
- Client Raylib TV4 sẽ dùng entry point riêng, tái sử dụng `client_connect`, `client_send_command`, `client_receiver_thread`, callback `client_set_message_handler` và widget ở `client/ui/widgets.*`. Callback chạy trên luồng nhận và chỉ mượn JSON đến khi trả về. Dữ liệu giữ lại cần được sao chép vào state riêng có khóa, còn Raylib vẽ từ bản sao trên luồng giao diện. UI gốc gọi `screen_game` trực tiếp, màn hình giữ lựa chọn thành trong biến nội bộ và `view_on_message` bỏ qua phản hồi gameplay. Panel riêng sẽ nối snapshot thật ở TV4-02, sau đó dùng server demo localhost để kiểm tra trước khi lobby hoàn tất.

## 2026-11-21 — Mốc lập kế hoạch

Đã kiểm tra hiện trạng branch `combat-castle` tại commit `0848a99` bằng cách đọc mã nguồn. Phần lâu đài đã có route và điểm gọi từ kinh tế, nhưng handler combat vẫn là stub và Raylib vẫn ở dạng preview. Các handler đội còn rỗng và chưa thấy định nghĩa `handle_toggle_ready`, vì vậy TV4 sẽ có đường kiểm thử riêng trước khi demo qua lobby.

Kế hoạch dùng file mới cho triển khai, adapter, build, fixture và panel TV4. Cách này bảo toàn code của các thành viên khác. Bộ test cô lập sẽ gọi handler thật với đội, kho và trạng thái trận dựng sẵn. Bài test tích hợp sẽ dùng helper kinh tế thật để xác minh lịch vàng. Bản demo Raylib sẽ dùng localhost và state dựng sẵn để thử nhiều client ngay cả khi lobby chưa hoàn tất.

Chưa triển khai gameplay hoặc chạy build/test. Task tiếp theo khi được giao là **TV4-01**, gồm xác nhận baseline, chốt contract và tạo khung kiểm thử chạy riêng.

## Nội dung ghi sau mỗi lượt

- Mã task, ngày và mốc branch/commit được dùng để xác minh.
- Kết quả triển khai, luồng server/client liên quan và lý do của quyết định kỹ thuật.
- File TV4 thay đổi và các điểm tích hợp dùng code thành viên khác qua giao diện hiện có.
- Lệnh chạy lại, dữ liệu chuẩn bị, ca kiểm thử đã chạy và kết quả thực tế.
- Hạn chế, điểm bàn giao cho thành viên khác và phần cần tiếp tục.
