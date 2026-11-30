# Castle Wars — Nghiệp vụ game

Tài liệu này chốt **luật chơi và việc hệ thống phải làm**, để cả nhóm code cùng một cách hiểu.

- Luật gốc: đề bài (đội, sản lượng, tường, vũ khí, 4 giờ).
- Luật bổ sung: thống nhất của nhóm ngày 11/11/2026. `WORK_PLAN.md` theo cùng luật này.
- Kiến trúc Client–Server nằm ở `README.md`. Gói tin của phần tài nguyên và khởi tạo trận nằm ở mục 11.

Server là nguồn sự thật duy nhất. Client chỉ gửi yêu cầu và hiển thị trạng thái server trả về hoặc đẩy xuống.

---

## 1. Trò chơi là gì

Nhiều đội, mỗi đội tối đa 3 người, chơi **4 giờ** trên cùng một trận.

Có hai phần bản đồ, khác nhau về quyền sở hữu:

| Phần | Số lượng | Ai dùng | Cạnh tranh |
|---|---|---|---|
| Bãi khai thác | 6 bãi **riêng cho từng đội** | Đội nào cũng có một bản sao giống nhau | Không. Đội này không chiếm mỏ của đội kia |
| Lâu đài | 3 lâu đài **dùng chung** | Cả trận một bộ | Có. Đội nào trả lời đúng trước thì chiếm |

Mỏ sinh gỗ, đá, sắt. Lâu đài sinh vàng. Hết giờ, hạng tính theo vàng, hòa thì xét sắt, rồi đá, rồi gỗ.

Trong lúc một bãi đang ra tài nguyên, người chơi vẫn mua đồ, gắn tường, bắn phá và tranh lâu đài. Các việc này chạy song song, không khóa lẫn nhau. Khóa duy nhất của mỏ là khóa **đúng bãi vừa trả lời sai**, trong 2 phút.

---

## 2. Thực thể

| Thực thể | Giới hạn | Ý nghĩa |
|---|---|---|
| Người chơi | Một tài khoản, một đội | Được khai thác nhiều bãi cùng lúc. Mỗi bãi vẫn chỉ một người |
| Đội | Tối đa 3 thành viên | Tài nguyên và kho đồ là của đội |
| Bãi khai thác | 6 bản sao / đội | Một bãi chỉ khai thác **một** loại tài nguyên tại một thời điểm |
| Lâu đài | 3, dùng chung | Có chủ hoặc trung lập, một câu hỏi hiện tại, nhiều lớp phòng thủ |
| Tường | Mua vào kho, rồi gắn lên thành mình giữ | Mỗi món là một lớp DEF, ở lại đến khi bị phá |
| Vũ khí | Mua vào kho, dùng một lần | Mất khỏi kho khi phá được một lớp |

Sản lượng mỗi 30 giây:

| Tài nguyên | Điều kiện | Mỗi 30 giây |
|---|---|---:|
| Gỗ | Bãi của đội đang đặt mục tiêu gỗ và không bị khóa | 30 |
| Đá | Cùng vậy, mục tiêu đá | 15 |
| Sắt | Cùng vậy, mục tiêu sắt | 5 |
| Vàng | Lâu đài đang có chủ, tính từ lúc đội đó chiếm thành | 5 / lâu đài |

Mỗi bãi và mỗi lâu đài có mốc riêng. Lần cộng đầu là 30 giây sau khi bắt đầu hoặc đổi loại. Vòng quét mỗi giây chỉ cộng một suất khi đến mốc, rồi hẹn mốc mới. Quét bị trễ không cộng bù các suất đã lỡ.

Một đội có 3 người nên có tối đa 3 bãi đang ra tài nguyên. Ba bãi còn lại là bãi dự phòng khi bãi đang đào bị khóa. Trần mỗi 30 giây của một đội là 3 bãi (tùy loại đang chọn) cộng tối đa 15 vàng nếu giữ cả 3 lâu đài.

---

## 3. Luật khai thác

### 3.1. Bãi riêng, câu hỏi chung

Mỗi đội nhận 6 bãi của riêng mình khi trận bắt đầu. Bãi không có chủ đối thủ.

Cả 6 bãi dùng **đúng 18 câu**, giống nhau cho mọi đội và **không đổi** suốt trận: mỗi bãi 3 câu, một câu gỗ, một câu đá, một câu sắt. Bãi 1 của đội A và bãi 1 của đội B dùng cùng một câu gỗ.

Ngân hàng lâu đài là một bộ khác, nhiều câu hơn, và được rút câu mới mỗi lần đổi chủ.

### 3.2. Một người nhiều bãi, một bãi một người, một loại tài nguyên

1. Người chơi chọn một bãi chưa có ai trong đội khai thác và chưa bị khóa.
2. Chọn một loại (gỗ, đá hoặc sắt) và trả lời câu của loại đó trên bãi đó.
3. Đúng: bãi đặt mục tiêu đúng loại đó. Suất đầu cộng sau 30 giây, rồi cứ 30 giây một suất cho **đội**.
4. Người đó được mở thêm bãi khác còn trống. Mỗi bãi giữ `miner_idx` và `next_yield_at` của riêng mình. Mở bãi thứ hai không dừng bãi thứ nhất.
5. Một bãi chỉ một người tại một thời điểm. Đồng đội không nộp câu vào bãi người này đang giữ.
6. Một bãi không ra hai loại cùng lúc. Không có chuyện giữ cả gỗ lẫn sắt trên cùng một bãi.

Đang ra gỗ mà muốn sang sắt: trả lời câu sắt của chính bãi đó.

- Đúng: mục tiêu đổi sang sắt ngay. Gỗ dừng ngay. Sắt được cộng lần đầu sau 30 giây. Nộp lại đúng câu sắt khi bãi đang ra sắt thì không đặt lại mốc.
- Sai: bãi bị khóa 2 phút (mục 3.3).

### 3.3. Trả lời sai

Sai ở bãi nào thì khóa **bãi đó** trong **2 phút**.

- Trong 2 phút bãi không nhận câu trả lời và không sinh tài nguyên.
- Hết 2 phút bãi về trống. Muốn đào lại thì trả lời đúng một câu của bãi đó.
- Các bãi khác người đó đang giữ vẫn chạy. Người đó cũng mở thêm một bãi trống, chưa khóa.
- Hai người còn lại không bị ảnh hưởng. Họ vẫn đào bãi của họ.
- Người chơi không bị khóa mua đồ, bắn thành hay trả lời câu lâu đài.

`WORK_PLAN.md` đang ghi phạt 60 giây. Thống nhất của nhóm là **2 phút**, và chỉ khóa một bãi.

### 3.4. Làm việc khác trong lúc đào

Bãi đang ra tài nguyên thì cứ ra. Người chơi đồng thời được mua, gắn phòng thủ, bắn và giành lâu đài. Không có trạng thái “đang bận” chặn lệnh khác.

---

## 4. Luật lâu đài

Ba lâu đài là phần duy nhất các đội tranh nhau. Mỗi lâu đài có một câu hỏi hiện tại, khó hơn câu ở mỏ. Câu này thuộc ngân hàng lâu đài, không nằm trong 18 câu mỏ.

### 4.1. Ai trả lời xong trước thì chiếm

Nhiều đội được cầm cùng câu hỏi hiện tại và nộp đáp án cùng lúc.

1. Server xử lý lần lượt dưới một khóa.
2. Đáp án đúng **đầu tiên** cho đúng câu đang hiện: đội đó chiếm ngay lập tức.
3. Ngay khi chiếm, server rút **một câu khác** trong ngân hàng lâu đài và gắn vào lâu đài. Câu cũ hết hiệu lực.
4. Đáp án nộp sau, kể cả đúng với câu cũ, bị từ chối vì câu đã đổi.
5. Sai: không chiếm, không đổi câu, không khóa người chơi. Đội khác vẫn đang đua trên cùng câu đó.
6. Chủ hiện tại không nộp câu của lâu đài mình đang giữ.

Vàng 5 đơn vị / 30 giây / lâu đài. Mốc đầu là 30 giây sau lúc chiếm thành. Đổi chủ thì chủ cũ mất lịch, chủ mới có mốc mới.

### 4.2. Khoảng trống trước khi có tường

Vừa chiếm xong, lâu đài chưa có lớp phòng thủ. Đội khác được phép trả lời câu mới ngay và chiếm lại nếu họ đúng trước.

Vì vậy đội phải **tích tài nguyên từ trước**. Chiếm xong thì gắn phòng thủ ngay trong kho, không chờ đào thêm rồi mới mua.

Khi đã có ít nhất một lớp DEF, đội khác chưa được nộp câu chiếm thành. Họ phải phá hết các lớp (mục 4.4) rồi câu hỏi mới mở lại.

### 4.3. Mua và gắn phòng thủ

Mua và gắn là hai bước, làm được trong lúc đang đào. Mọi thành viên trong đội đều được mua và gắn. Tài nguyên trừ trên kho chung.

Chỉ đội đang giữ lâu đài mới gắn lên lâu đài đó. Mỗi lâu đài gắn nhiều món. Mỗi món là một lớp riêng, không cộng thành một chỉ số rồi mới so đòn.

| Vật phẩm | DEF | Giá |
|---|---:|---|
| Fence | 200 | 200 gỗ, 50 đá |
| Wood wall | 1000 | 1000 gỗ, 100 đá, 100 sắt |
| Stone wall | 3000 | 200 gỗ, 1000 đá, 200 sắt |
| Legend wall | 8000 | 1000 gỗ, 2000 đá, 1000 sắt |

Thiếu tài nguyên thì từ chối cả giao dịch, không trừ một phần. Gắn thì trừ một món trong kho và thêm một lớp. Hết món trong kho thì không gắn được.

### 4.4. Phá phòng thủ

Vũ khí nằm trong kho đội và chỉ dùng một lần.

| Vũ khí | ATK | Giá |
|---|---:|---|
| Ballista | 1000 | 1500 gỗ, 200 sắt |
| Catapult | 3000 | 400 gỗ, 1500 đá, 300 sắt |
| Cannon | 8000 | 500 gỗ, 2500 đá, 1800 sắt |

Đòn hợp lệ khi **ATK ≥ DEF của lớp ngoài cùng** (lớp gắn sau cùng).

| Vũ khí | Phá được |
|---|---|
| Ballista (1000) | Fence (200), Wood wall (1000) |
| Catapult (3000) | Fence, Wood wall, Stone wall (3000) |
| Cannon (8000) | Cả bốn, kể cả Legend wall (8000) |

- Còn lớp phòng thủ: chưa được nộp câu chiếm thành.
- Một phát phá một lớp. Phá được thì xóa lớp đó và trừ một vũ khí.
- ATK thấp hơn lớp ngoài cùng: từ chối, vũ khí còn trong kho.
- Không bắn lâu đài của đội mình.
- Phá nốt lớp cuối: thành mở câu hỏi hiện tại. Tường đã vỡ không chuyển sang chủ mới.
- Trong lúc thành đang có tường, đội khác vẫn đào mỏ và vẫn mua vũ khí. Chỉ riêng việc nộp câu chiếm thành là chưa mở.

Ví dụ: thành có Fence, sau đó gắn Stone wall. Lớp ngoài là Stone wall (3000). Ballista bị từ chối. Catapult phá Stone wall rồi biến mất. Lượt sau mới tới Fence. Hết Fence thì câu hỏi mở, ai đúng trước được chiếm, câu lại bị đổi.

---

## 5. Thông tin các team trong Lobby đều thấy

Các team trong cùng Lobby xem được:

- Kho gỗ, đá, sắt, vàng của mọi team trong Lobby.
- Từng lâu đài: đội đang giữ, các lớp từ ngoài vào trong, DEF từng lớp. Không còn lớp thì DEF = 0 và câu hỏi đang mở.

Tiến độ 6 bãi (mục tiêu đang đào, thời gian khóa, ai đang giữ bãi) chỉ cần hiện cho **team mình**. State và sự kiện của Lobby không hiển thị cho Lobby khác.

---

## 6. Kết thúc trận và xếp hạng

- Trận kéo dài 4 giờ kể từ lúc server bắt đầu.
- Hết giờ: dừng tick, không nhận thêm trả lời, mua, gắn, bắn, chiếm.
- Hạng các đội đã vào trận:
  1. Nhiều vàng hơn xếp trên.
  2. Vàng bằng nhau thì xét sắt.
  3. Sắt bằng nhau thì xét đá.
  4. Đá bằng nhau thì xét gỗ.
  5. Bằng cả bốn thì đồng hạng.

Nhóm đã chốt tiêu chí thứ tư là **gỗ**. Không thêm tài nguyên đồng.

---

## 7. Luồng người chơi

```text
Đăng ký / Đăng nhập
        │
        ▼
Chọn hoặc tạo Lobby ── mỗi Lobby tối đa 8 team, mỗi team tối đa 3 người
        │
        ▼
Tạo hoặc tham gia team trong Lobby; chủ Lobby là leader team mình tạo
        │
        ▼
START_GAME (chủ Lobby, khi mọi team đã Ready)
  mỗi đội: resources = 0, stock = 0, 6 bãi trống
  Lobby:    3 lâu đài trung lập, DEF = 0, mỗi lâu đài một câu
  broadcast GAME_STARTED trong Lobby (start_time, end_time)
        │
        ├─ GET_QUESTION scope=mine → SUBMIT_ANSWER
        │    đúng: bãi ra một loại mỗi 30 giây, broadcast MINE_UPDATE trong Lobby
        │    đổi loại: nộp câu của loại mới trên cùng bãi
        │    sai: khóa đúng bãi 120 giây, người đó nhận bãi trống khác
        ├─ BUY_ITEM bất kỳ lúc nào → cộng stock, trừ gỗ / đá / sắt
        ├─ GET_RESOURCES: tài nguyên, stock và bãi của các team trong Lobby
        ├─ Lâu đài DEF = 0: SUBMIT_ANSWER scope=castle, ai đúng trước chiếm ngay, đổi câu ngay
        ├─ Chủ thành EQUIP_DEFENSE ngay để đóng câu hỏi
        └─ ATTACK_CASTLE phá từng lớp ngoài vào trong, rồi mới đua câu
        │
        ▼
Quét mỗi giây, cộng khi đến mốc riêng của bãi hoặc lâu đài trong từng Lobby: RESOURCE_TICK
        │
        ▼
now >= end_time → is_running = 0 → MATCH_RESULT
hạng: vàng → sắt → đá → gỗ
```

---

## 8. Việc từng phần phải làm

### Sảnh và đội (TV2) — đã triển khai

- Người chơi chọn/tạo Lobby trước; số Lobby không giới hạn, mỗi Lobby tối đa 8 team.
- Người tạo Lobby là chủ; họ tạo team riêng và trở thành team leader. Mỗi team tối đa 3 thành viên.
- Người chơi trong cùng Lobby có thể xin vào, mời, duyệt, rời, kick, giải tán team, xem danh sách team/thành viên và tự cập nhật Ready.
- Chủ Lobby được start khi Lobby có ít nhất 2 team, mọi người đã thuộc team và tất cả team Ready.
- Team, sự kiện và trạng thái trận được cô lập theo Lobby; quyền chủ Lobby chuyển theo quy tắc khi chủ rời đi.

### Trận, mỏ, cửa hàng (TV3)

Năm lệnh đã gắn trong `server/router.c`: `START_GAME`, `GET_QUESTION`, `SUBMIT_ANSWER`, `BUY_ITEM`, `GET_RESOURCES`. Field của từng lệnh nằm ở mục 11.

- `START_GAME`: chủ Lobby bắt đầu khi có ít nhất 2 team, mọi người trong Lobby đã thuộc team và tất cả team đều `is_ready`. Reset state chỉ trong Lobby đó; broadcast `GAME_STARTED` cho các thành viên của Lobby.
- `GET_QUESTION` / `SUBMIT_ANSWER` với `scope = "mine"`. Đúng thì đặt mục tiêu. Sai thì `unlock_at = now + 120`, gỡ người khỏi bãi, broadcast `MINE_UPDATE` trong Lobby. `scope = "castle"` chuyển cho TV4.
- Quét mỗi giây theo từng Lobby: bãi đến `next_yield_at` thì cộng một suất và hẹn lại 30 giây. Lâu đài đến `next_gold_at` thì cộng 5 vàng. Có suất thì broadcast `RESOURCE_TICK` tới Lobby tương ứng.
- `BUY_ITEM` theo bảng giá mục 4.3 và 4.4, cộng `stock`. Lệnh mua không bị chặn bởi trạng thái đang đào hay đang đánh.
- `GET_RESOURCES`: tài nguyên mọi team trong Lobby người hỏi; `stock` và 6 bãi chỉ của team người hỏi.
- Hết 4 giờ: kết thúc trận của Lobby đó, broadcast `MATCH_RESULT` cho Lobby.

### Công và thủ thành (TV4)

- Nhiều đội nộp một câu lâu đài cùng lúc. Đáp án đúng đầu tiên đổi chủ, rút câu mới, câu cũ hết hạn.
- Thành còn lớp DEF thì từ chối nộp câu.
- Gắn tường: chỉ chủ thành, trừ kho, thêm lớp ngoài cùng. Gắn xong thì câu chiếm thành đóng lại.
- Xem phòng thủ 3 lâu đài.
- Bắn: ATK ≥ DEF lớp ngoài cùng thì xóa một lớp và tiêu một vũ khí. Yếu hơn thì từ chối, giữ vũ khí. Hết lớp thì mở lại câu hiện tại.

### Hạ tầng (TV1)

- Lệnh chỉ chạy khi đúng phiên, đang trong đội, trận đã bắt đầu và chưa hết giờ.
- Một khóa cho tài nguyên, bãi, lâu đài, kho. Tick và lệnh người chơi không cộng trừ cùng lúc.
- Không đặt thêm khóa “người chơi đang làm việc khác”.
- Ghi log đào, khóa bãi, mua, gắn, bắn, đổi chủ lâu đài, kết quả trận.

---

## 9. Luật chốt

Đổi một dòng thì sửa file này trước khi sửa code.

| Tình huống | Cách làm |
|---|---|
| Mỏ của ai | Mỗi đội một bộ 6 bãi. Không cướp mỏ đối thủ |
| Một bãi ra mấy loại | Đúng một loại. Đổi loại thì loại cũ ngừng |
| Một người mấy bãi | Nhiều bãi cùng lúc. Mỗi bãi một người. Sai chỉ khóa bãi vừa nộp |
| 18 câu mỏ | Cố định, giống nhau mọi đội, không đổi sau khi trả lời |
| Câu lâu đài | Một câu hiện tại / lâu đài, rút từ ngân hàng riêng. Chiếm xong thì đổi câu ngay |
| Hai đội nộp đúng cùng lúc | Đội server xử lý trước chiếm. Đội sau bị từ chối vì câu đã đổi |
| Sai câu lâu đài | Không chiếm, không đổi câu, không khóa người chơi |
| Sai câu mỏ | Khóa đúng bãi 120 giây, bãi đó không sinh tài nguyên, người đó đào bãi khác được |
| Cờ sẵn sàng | TV2 cập nhật `Team.is_ready` khi mọi thành viên của team Ready. `START_GAME` đọc cờ, không tự đặt |
| Thành vừa chiếm, DEF = 0 | Đội khác được đua câu mới ngay |
| Thành còn tường | Phải phá hết lớp rồi mới được nộp câu |
| Hành động song song | Đào, mua, gắn, bắn, nộp câu thành không chặn nhau |
| Ai được mua, trả lời, bắn, gắn | Mọi thành viên. Kho là của đội |
| Ai bắt đầu trận | Chủ Lobby, khi có ít nhất 2 team, không còn người chơi chưa có team và tất cả team Ready |
| Thắng sớm | Không có |
| Hạng | Vàng, rồi sắt, rồi đá, rồi gỗ. Hòa cả bốn thì đồng hạng |
| Thời điểm cộng tài nguyên | 30 giây sau khi mở bãi, đổi loại, hoặc chiếm thành. Đúng lại cùng loại thì giữ mốc cũ |

---

## 10. Code TV3 đã theo luật này

`Team` có `mines[6]` và `stock[]`. Mỏ không còn là mảng dùng chung. `EVENT_MINE_UPDATE` nằm trong `protocol.h`.

`server/modules/economy.c` làm `START_GAME`, câu hỏi mỏ, chấm đáp án, `BUY_ITEM`, `GET_RESOURCES`, tick 30 giây (kể cả 5 vàng mỗi lâu đài có chủ) và `MATCH_RESULT`. `scope = "castle"` được chuyển sang `handle_castle_question` / `handle_castle_answer`.

TV4 vẫn hiện thực thân hai hàm đó, gắn tường, bắn phá từng lớp ngoài cùng, và trừ `Team.stock[]`. `combat_prepare_castles()` hiện chỉ gán `active_question_id` tạm.

---

## 11. Giao thức phần tài nguyên và khởi tạo trận

Mọi lệnh là một dòng JSON kết thúc bằng `\r\n`.

```json
{"cmd": "BUY_ITEM", "token": "<session>", "data": {}}
```

Trả lời người gửi:

```json
{"status": 200, "msg": "...", "data": {}}
```

Đẩy sự kiện:

```json
{"event": "RESOURCE_TICK", "payload": {}}
```

`status` dùng 200, 400, 403, 409, 500. Router xác thực session; handler của `START_GAME` xác nhận người gửi là chủ Lobby. Bốn lệnh chơi còn lại cần trận trong Lobby người gửi đang chạy.

### 11.1. Biến trên đội

```c
typedef struct {
    int          site_id;     /* 1..6 */
    int          miner_idx;   /* chỉ số trong members[], -1 = không ai giữ */
    int          has_target;  /* 1 = đang ra tài nguyên */
    ResourceType target;      /* RES_WOOD | RES_STONE | RES_IRON */
    time_t       unlock_at;   /* 0 = không khóa; > now = đang khóa */
} TeamMine;
```

`Team` thêm `TeamMine mines[6]` và `int stock[ITEM_COUNT]`. `ItemId` dùng chung với TV4: `fence`, `wood_wall`, `stone_wall`, `legend_wall`, `ballista`, `catapult`, `cannon`.

Mỗi Lobby giữ `is_running`, `start_time`, `end_time = start_time + 14400`, cùng team, tài nguyên, mỏ và lâu đài riêng.

18 câu mỏ trong `questions.json`, khóa `(site_id, resource)`. `answer` là chỉ số 0..3 và không gửi xuống client. Câu lâu đài nằm cùng file dưới khóa `castles`; TV4 rút câu, TV3 chỉ gọi hàm gắn câu đầu lúc start.

### 11.2. START_GAME

`data` trống. Thành công thì trả cho chủ Lobby và broadcast `GAME_STARTED` tới các thành viên của Lobby:

```json
{
  "start_time": 1762800000,
  "end_time": 1762814400,
  "duration_sec": 14400,
  "tick_sec": 30,
  "sites": [1, 2, 3, 4, 5, 6],
  "castles": [
    {"castle_id": 1, "owner_team_id": -1, "def_total": 0}
  ]
}
```

Chủ Lobby chỉ start khi Lobby có ít nhất hai team, không còn người chơi chưa thuộc team và mọi team đều `is_ready`. Trận đã chạy hoặc chưa đủ điều kiện thì trả 409.

Trong một lần giữ `state_mutex`: chỉ state của Lobby đó được reset; tài nguyên và `stock` về 0; mỗi team có 6 bãi trống; 3 lâu đài trung lập, hết lớp tường; `is_running = 1`; thành viên trong Lobby sang `STATE_IN_GAME`.

### 11.3. GET_QUESTION và SUBMIT_ANSWER

Nhánh mỏ dùng `scope = "mine"`. `scope = "castle"` gọi handler TV4.

Xin câu:

```json
{"scope": "mine", "site_id": 1, "resource": "wood"}
```

`resource` là `wood`, `stone` hoặc `iron`. Được lấy câu khi bãi không khóa, và bãi đang trống hoặc chính người này đang giữ. Đang giữ bãi khác không cản.

```json
{
  "scope": "mine",
  "site_id": 1,
  "resource": "wood",
  "question_id": "mine-1-wood",
  "prompt": "...",
  "choices": ["A", "B", "C", "D"]
}
```

400 khi thiếu field hoặc `resource` lạ. 403 khi bãi đang khóa, `data` kèm `unlock_at`. 409 khi đồng đội đang giữ bãi này.

Nộp đáp án:

```json
{"scope": "mine", "question_id": "mine-1-wood", "answer": 0}
```

Đúng:

```json
{"correct": 1, "site_id": 1, "resource": "wood", "yield_per_tick": 30}
```

Sai:

```json
{"correct": 0, "site_id": 1, "locked_sec": 120, "unlock_at": 1762800120}
```

Sau mỗi lần chấm, `broadcast_to_team(team_id, "MINE_UPDATE", ...)`:

```json
{
  "site_id": 1,
  "miner": "alice",
  "state": "active",
  "resource": "wood",
  "unlock_at": 0
}
```

`state` là `idle`, `active` hoặc `locked`. Khi sai, `miner` là chuỗi rỗng và không có `resource`. Sự kiện này chỉ đi trong đội.

### 11.4. BUY_ITEM

```json
{"item": "ballista"}
```

```json
{
  "item": "ballista",
  "stock": 1,
  "resources": {"wood": 100, "stone": 40, "iron": 0, "gold": 0}
}
```

400 khi tên item lạ. 409 khi không đủ tài nguyên; kho giữ nguyên. Mua chỉ tăng `stock`. TV4 trừ `stock` lúc gắn tường hoặc bắn.

### 11.5. GET_RESOURCES

`data` trống.

```json
{
  "teams": [
    {"team_id": 1, "team_name": "A", "wood": 90, "stone": 15, "iron": 5, "gold": 10}
  ],
  "my_stock": {
    "fence": 0, "wood_wall": 0, "stone_wall": 0, "legend_wall": 0,
    "ballista": 1, "catapult": 0, "cannon": 0
  },
  "my_mines": [
    {"site_id": 1, "state": "active", "resource": "wood", "miner": "alice", "unlock_at": 0}
  ]
}
```

### 11.6. RESOURCE_TICK và MATCH_RESULT

Tick gửi cho mọi client:

```json
{
  "server_time": 1762800030,
  "elapsed_sec": 30,
  "remaining_sec": 14100,
  "teams": [
    {
      "team_id": 1,
      "wood": 30, "stone": 0, "iron": 0, "gold": 5,
      "delta": {"wood": 30, "stone": 0, "iron": 0, "gold": 5}
    }
  ]
}
```

Vàng đọc từ `Castle.owner_team_id`. Tick không sửa lớp phòng thủ.

Khi `now >= end_time`, đặt `is_running = 0` rồi broadcast `MATCH_RESULT`:

```json
{
  "rankings": [
    {"rank": 1, "team_id": 2, "team_name": "B", "gold": 40, "iron": 20, "stone": 15, "wood": 90}
  ]
}
```

Không có lệnh client để kết thúc trận. Session người chơi về `STATE_IN_TEAM`.

### 11.7. Việc cần chốt với nhóm

- TV2 gán `Team.is_ready`. TV3 chỉ đọc trong `START_GAME`.
- TV4 có hàm gắn câu hỏi lâu đài lúc start, và tự xử lý câu hỏi khi `scope` là `castle`.
- TV4 trừ `Team.stock[]` khi gắn tường hoặc bắn.
- `EVENT_MINE_UPDATE` đã có trong `protocol.h`, cùng `GAME_STARTED`, `RESOURCE_TICK`, `MATCH_RESULT`.
