# Castle Wars — API tài nguyên và khởi tạo trận

Hợp đồng gói tin của phần TV3, bám đúng `server/modules/economy.c`. Luật chơi nằm ở `BUSINESS.md`. File này dùng khi viết client hoặc nối lệnh của TV4.

Một dòng JSON, kết thúc bằng `\r\n`.

Client gửi:

```json
{"cmd": "BUY_ITEM", "token": "<session>", "data": {}}
```

Server trả người gửi:

```json
{"status": 409, "error": "TEAM_NOT_READY", "msg": "Every team must be ready."}
```

Lệnh thành công không có `error`. Lệnh lỗi của economy có `error`, đúng chuỗi trong `common/protocol.h`. `msg` là tiếng Anh để hiện cho người chơi. Client rẽ nhánh theo `error`, không theo câu `msg`.

Server đẩy sự kiện:

```json
{"event": "RESOURCE_TICK", "payload": {}}
```

`token` nằm ở root, không nằm trong `data`. Router đối chiếu token với phiên nếu client gửi kèm. Field lệnh nằm trong `data`. Nếu không có object `data`, router đưa cả request vào handler.

| `status` | Ý nghĩa |
|---:|---|
| 200 | Lệnh hợp lệ. Câu mỏ trả lời sai vẫn là 200. `data.correct` mới là kết quả chấm |
| 400 | Thiếu field, sai kiểu, `scope` hoặc `item` lạ |
| 401 | Chưa đăng nhập, hoặc token không khớp phiên |
| 403 | Không đủ quyền, chưa có team, hoặc bãi đang khóa |
| 404 | Lobby hoặc câu hỏi không tồn tại |
| 409 | Trùng trạng thái: trận đã chạy, chưa ready, bãi đã có người khác, không đủ tài nguyên |
| 500 | Không tạo được JSON, hoặc nhánh lâu đài TV4 chưa làm |

Router chặn trước khi vào handler:

| Lệnh | Đăng nhập | Đội trưởng | Trận đang chạy |
|---|---|---|---|
| `START_GAME` | có | Chủ Lobby (được kiểm tra trong handler) | không yêu cầu |
| `GET_QUESTION` | có | không | `is_running == 1` |
| `SUBMIT_ANSWER` | có | không | `is_running == 1` |
| `BUY_ITEM` | có | không | `is_running == 1` |
| `GET_RESOURCES` | có | không | `is_running == 1` |

---

## Hằng số

| Tên | Giá trị |
|---|---:|
| `TICK_SCAN_SEC` | 1 |
| `TICK_INTERVAL_SEC` | 30 |
| `GAME_DURATION_SEC` | 14400 |
| `MINE_COUNT` | 6 |
| `CASTLE_COUNT` | 3 |
| `MINE_LOCK_SEC` | 120 |
| `YIELD_WOOD` / `YIELD_STONE` / `YIELD_IRON` / `YIELD_GOLD` | 30 / 15 / 5 / 5 |
| `MAX_TEAMS` | 8 team mỗi Lobby |
| `MAX_MEMBERS_PER_TEAM` | 3 |

Một luồng quét mỗi giây. Mỗi bãi và mỗi lâu đài tự giữ mốc cộng kế tiếp. Đúng hạn thì cộng một suất rồi đặt mốc mới là `now + 30`. Vòng quét bị trễ vẫn chỉ cộng một suất, không cộng bù các suất đã lỡ.

---

## Biến server

`Team`

| Biến | Kiểu | Ai ghi |
|---|---|---|
| `team_id` | int | TV2. `session->team_id` phải trùng giá trị này |
| `lobby_id` | int | TV2. Team thuộc đúng một Lobby |
| `team_name` | char[32] | TV2 |
| `members[][]` | username | TV2. Handler mỏ tìm người chơi trong mảng này |
| `member_count` | int | TV2. Đội `member_count == 0` không vào trận và không có trong bảng tài nguyên |
| `leader_idx` | int | TV2 |
| `resources.wood/stone/iron/gold` | int | TV3. Mua trừ gỗ, đá, sắt. Tick cộng cả bốn |
| `stock[ITEM_COUNT]` | int | TV3 cộng khi mua. TV4 trừ khi gắn tường hoặc bắn |
| `mines[6]` | `TeamMine` | TV3. Mỗi đội một bản sao, không tranh với đội khác |
| `is_ready` | int | TV2 tính từ trạng thái Ready của mọi thành viên. `START_GAME` chỉ đọc |

`TeamMine`

| Biến | Ý nghĩa |
|---|---|
| `site_id` | 1..6 |
| `miner_idx` | Chỉ số trong `members[]`. −1 là không ai giữ |
| `has_target` | 1 thì bãi đang ra `target` |
| `target` | `RES_WOOD`, `RES_STONE` hoặc `RES_IRON`. Chỉ có nghĩa khi `has_target == 1` |
| `unlock_at` | 0 là không khóa. Lớn hơn `now` thì bãi bị khóa đến thời điểm đó |
| `next_yield_at` | 0 là chưa hẹn. Khác 0 là thời điểm cộng suất kế tiếp |

`GameState`

| Biến | Ý nghĩa |
|---|---|
| `lobbies[]` | Mỗi Lobby giữ `is_running`, thời gian trận, danh sách team và ba lâu đài riêng; state trận không dùng chung giữa các Lobby |
| `Lobby.is_running` | 1 khi trận trong Lobby đang diễn ra. Hết giờ thì về 0 và các lệnh chơi của Lobby bị từ chối |
| `Lobby.start_time`, `Lobby.end_time` | Unix time. `end_time = start_time + 14400` |
| `Lobby.castles[3]` | Ba lâu đài riêng cho trận của Lobby |
| `Castle.owner_team_id`, `gold_owner_id`, `next_gold_at` | Chủ thành và lịch vàng, tách biệt theo Lobby |
| `Castle.def_total`, `def_layers`, `def_layer_count`, `active_question_id` | Trạng thái phòng thủ/câu hỏi của từng lâu đài trong Lobby |

`stock` theo `ItemId`: `fence`, `wood_wall`, `stone_wall`, `legend_wall`, `ballista`, `catapult`, `cannon`.

Trạng thái một bãi trên dây là chuỗi:

| `state` | Điều kiện |
|---|---|
| `locked` | `unlock_at > now` |
| `active` | có mục tiêu và không khóa |
| `idle` | còn lại |

---

## Logic đang chạy

- Một người được giữ nhiều bãi `active` cùng lúc. Mỗi bãi vẫn một người: người khác trong đội nộp câu vào bãi đang có chủ thì 409 `SITE_TAKEN`. Các bãi không chia sẻ mốc `next_yield_at`.
- Team, tài nguyên, bãi mỏ, lâu đài, ticker và kết quả trận được cô lập theo Lobby.
- Một bãi chỉ ra một loại. Nộp đúng câu loại mới thì đổi `target` ngay và đặt `next_yield_at = now + 30`. Loại cũ dừng ngay, loại mới được cộng lần đầu sau 30 giây.
- Nộp lại đúng cùng loại trên bãi đang chạy thì giữ nguyên `next_yield_at`.
- Sai: `has_target = 0`, `miner_idx = -1`, `next_yield_at = 0`, `unlock_at = now + 120`. Hết khóa bãi vẫn trống cho đến câu đúng mới.
- Mua, xem tài nguyên và đào không chặn nhau. Không có cờ "đang bận".
- 18 câu mỏ dùng chung, khóa `(site_id, resource)`. Server nạp `questions.json` nếu đủ 18 câu phủ 6 bãi × gỗ/đá/sắt. File hỏng thì dùng bộ câu nhúng trong `economy.c`. Đáp án không bao giờ gửi xuống client.
- `scope` là `castle` thì `GET_QUESTION` và `SUBMIT_ANSWER` gọi `handle_castle_question` / `handle_castle_answer`. Hai hàm đó hiện trả 500.

Chưa làm, thuộc TV4: đua câu lâu đài, đổi câu khi chiếm, gắn tường, phá lớp DEF, trừ `stock` khi dùng đồ.

---

## START_GAME

Không có field trong `data`.

Điều kiện ghi trạng thái: người gửi là chủ Lobby, trận trong Lobby chưa chạy, có ít nhất 2 team, không còn người chơi trong Lobby chưa thuộc team và tất cả team đều Ready.

Khi thành công, state chỉ reset trong Lobby được bắt đầu: tài nguyên và `stock` về 0, sáu bãi mỗi team về trống, ba lâu đài về trung lập, `def_total = 0`, không còn lớp tường. `is_running = 1` cho Lobby đó; các session thuộc Lobby chuyển sang `STATE_IN_GAME`.

Trả cho chủ Lobby, status 200, `msg` là `Match started.` Không có `error`. Event `GAME_STARTED` được broadcast tới các thành viên của Lobby đó.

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

| status | error | msg |
|---:|---|---|
| 403 | `NOT_IN_LOBBY` | You are not in a lobby. |
| 404 | `LOBBY_NOT_FOUND` | Lobby no longer exists. |
| 403 | `NOT_LOBBY_OWNER` | Only the lobby owner can start the match. |
| 409 | `MATCH_ALREADY_STARTED` | The match has already started. |
| 409 | `NOT_ENOUGH_TEAMS` | At least two teams are required. |
| 409 | `PLAYER_WITHOUT_TEAM` | Every player in the lobby must be on a team. |
| 409 | `TEAM_NOT_READY` | Every team must be ready. |
| 500 | `START_PAYLOAD_FAILED` | Could not build the match start payload. |

---

## GET_QUESTION

```json
{"scope": "mine", "site_id": 1, "resource": "wood"}
```

| Field | Kiểu | Ràng buộc |
|---|---|---|
| `scope` | string | `mine` hoặc `castle` |
| `site_id` | number | 1..6. Chỉ dùng khi `mine` |
| `resource` | string | `wood`, `stone`, `iron`. Chỉ dùng khi `mine` |

Được lấy câu khi bãi không khóa, và bãi đang trống hoặc chính người này đang giữ. Người này đang giữ bãi khác không cản. Lệnh này không ghi `TeamMine`.

Status 200, `msg` là `OK`:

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

`question_id` luôn là `mine-<site_id>-<resource>`.

| status | error | msg | `data` |
|---:|---|---|---|
| 400 | `INVALID_REQUEST` | Request data is invalid. | không có |
| 400 | `MISSING_SCOPE` | Field scope is required. | không có |
| 400 | `INVALID_SCOPE` | Scope must be mine or castle. | không có |
| 400 | `MISSING_SITE` | site_id and resource are required. | không có |
| 400 | `INVALID_SITE` | site_id must be from 1 to 6. | không có |
| 404 | `QUESTION_UNAVAILABLE` | No question is available for this site. | không có |
| 403 | `NOT_IN_TEAM` | You are not on a team. | không có |
| 403 | `NOT_TEAM_MEMBER` | You are not a member of this team. | không có |
| 403 | `MINE_LOCKED` | This site is locked. | `site_id`, `unlock_at` |
| 409 | `SITE_TAKEN` | A teammate is already mining this site. | không có |
| 500 | không có | `Cau hoi lau dai dang duoc TV4 phat trien` | khi `scope` là `castle`, TV4 chưa đổi |

---

## SUBMIT_ANSWER

```json
{"scope": "mine", "question_id": "mine-1-wood", "answer": 0}
```

| Field | Kiểu | Ràng buộc |
|---|---|---|
| `scope` | string | `mine` hoặc `castle` |
| `question_id` | string | `mine-<site 1..6>-<wood\|stone\|iron>` |
| `answer` | number | 0..3, chỉ số trong `choices` |

Cùng điều kiện vào bãi với `GET_QUESTION`.

Đúng thì ghi `has_target = 1`, `target`, `miner_idx`, `unlock_at = 0`. Bãi mới hoặc đổi loại thì `next_yield_at = now + 30`. Đúng lại cùng loại thì không đụng mốc đó. Status 200, `msg` là `Correct.`:

```json
{"correct": 1, "site_id": 1, "resource": "wood", "yield_per_tick": 30}
```

`yield_per_tick` là 30, 15 hoặc 5 tùy `wood`, `stone`, `iron`.

Sai thì ghi `has_target = 0`, `miner_idx = -1`, `next_yield_at = 0`, `unlock_at = now + 120`. Status vẫn 200, `msg` là `Incorrect.`:

```json
{"correct": 0, "site_id": 1, "locked_sec": 120, "unlock_at": 1762800120}
```

Ngay sau đó event `MINE_UPDATE`, chỉ gửi các session có `team_id` bằng `session->team_id` của người nộp:

```json
{
  "site_id": 1,
  "miner": "alice",
  "state": "active",
  "resource": "wood",
  "unlock_at": 0
}
```

Khi sai, `miner` là chuỗi rỗng, `state` là `locked`, và không có `resource`.

| status | error | msg |
|---:|---|---|
| 400 | `INVALID_REQUEST` | Request data is invalid. |
| 400 | `MISSING_SCOPE` | Field scope is required. |
| 400 | `INVALID_SCOPE` | Scope must be mine or castle. |
| 400 | `MISSING_ANSWER` | question_id and answer are required. |
| 400 | `INVALID_QUESTION_ID` | question_id is invalid. |
| 400 | `INVALID_ANSWER` | Answer must be an integer from 0 to 3. |
| 404 | `QUESTION_NOT_FOUND` | That question does not exist. |
| 403 | `NOT_IN_TEAM` | You are not on a team. |
| 403 | `NOT_TEAM_MEMBER` | You are not a member of this team. |
| 403 | `MINE_LOCKED` | This site is locked. `data` có `site_id` và `unlock_at` |
| 409 | `SITE_TAKEN` | A teammate is already mining this site. |
| 500 | không có | `Chiem lau dai dang duoc TV4 phat trien` khi `scope` là `castle` |

---

## BUY_ITEM

```json
{"item": "ballista"}
```

`item` là một trong bảy tên dưới. Thiếu tài nguyên thì không trừ field nào và không tăng `stock`. Đủ thì trừ đúng giá và `stock[item] += 1`. Vàng không nằm trong giá.

| `item` | Gỗ | Đá | Sắt | Việc của TV4 sau khi mua |
|---|---:|---:|---:|---|
| `fence` | 200 | 50 | 0 | +200 DEF |
| `wood_wall` | 1000 | 100 | 100 | +1000 DEF |
| `stone_wall` | 200 | 1000 | 200 | +3000 DEF |
| `legend_wall` | 1000 | 2000 | 1000 | +8000 DEF |
| `ballista` | 1500 | 0 | 200 | 1000 ATK, một lần |
| `catapult` | 400 | 1500 | 300 | 3000 ATK, một lần |
| `cannon` | 500 | 2500 | 1800 | 8000 ATK, một lần |

Status 200, `msg` là `Purchase complete.`:

```json
{
  "item": "ballista",
  "stock": 1,
  "resources": {"wood": 0, "stone": 40, "iron": 0, "gold": 0}
}
```

| status | error | msg |
|---:|---|---|
| 400 | `INVALID_REQUEST` | Request data is invalid. |
| 400 | `MISSING_ITEM` | Field item is required. |
| 400 | `INVALID_ITEM` | Item is invalid. |
| 403 | `NOT_IN_TEAM` | You are not on a team. |
| 409 | `INSUFFICIENT_RESOURCES` | Not enough resources. |

---

## GET_RESOURCES

Không có field trong `data`. Không ghi trạng thái.

Status 200, `msg` là `OK`:

```json
{
  "teams": [
    {"team_id": 0, "team_name": "A", "wood": 30, "stone": 0, "iron": 0, "gold": 5}
  ],
  "my_stock": {
    "fence": 0,
    "wood_wall": 0,
    "stone_wall": 0,
    "legend_wall": 0,
    "ballista": 1,
    "catapult": 0,
    "cannon": 0
  },
  "my_mines": [
    {
      "site_id": 1,
      "state": "active",
      "resource": "wood",
      "miner": "alice",
      "unlock_at": 0
    }
  ]
}
```

### Kho đồ của team và event `TEAM_STOCK`

Kho đồ là **của cả team**, không phải của người mua: `Team.stock[ITEM_COUNT]` nằm trong struct `Team` (một bản duy nhất trong `g_game_state`, cùng chỗ với `Team.resources`). `BUY_ITEM` trừ `Team.resources` và cộng `Team.stock[item]`, nên mọi thành viên cùng dùng chung. TV4 gắn tường/bắn thì trừ cùng mảng này. Kho reset về 0 khi `START_GAME`, không lưu DB.

Sau mỗi thay đổi kho, server gửi event `TEAM_STOCK` cho mọi session của team (kể cả người thực hiện) để UI đồng đội cập nhật ngay, không cần `GET_RESOURCES`:

```json
{
  "team_id": 1,
  "actor": "alice",
  "item": "cannon",
  "stock": {"fence": 0, "wood_wall": 2, "stone_wall": 0, "legend_wall": 0, "ballista": 0, "catapult": 0, "cannon": 1},
  "resources": {"wood": 100, "stone": 40, "iron": 0, "gold": 0}
}
```

`item` rỗng khi kho đổi do TV4 (gắn tường, bắn). Hàm `economy_broadcast_team_stock(team_id, actor, item)` được gọi sau khi nhả `state_mutex`.

`teams` là mọi đội có `member_count > 0`. `my_stock` và `my_mines` chỉ của đội người hỏi. `my_mines` luôn có 6 phần tử. Bãi `idle` hoặc `locked` không có field `resource`. Bãi không ai giữ thì `miner` là chuỗi rỗng.

403 `NOT_IN_TEAM`, `msg` là `You are not on a team.`, nếu `session->team_id` không tìm thấy đội. 500 `RESPONSE_FAILED`, `msg` là `Could not build the response.`, nếu không cấp được object JSON.

---

## RESOURCE_TICK

Không có lệnh client. `ticker_thread_func` ngủ 1 giây rồi quét. Không có luồng riêng cho từng bãi.

Chỉ chạy khi `is_running == 1` và `now < end_time`. Không có suất nào đến hạn thì không gửi event.

Bãi được cộng khi `has_target == 1`, `next_yield_at != 0` và `now >= next_yield_at`. Cộng đúng một suất 30 / 15 / 5 rồi đặt `next_yield_at = now + 30`. Lâu đài được cộng 5 vàng khi `now >= next_gold_at`. Mốc vàng bắt đầu lúc `economy_on_castle_owner` đổi chủ: lần đầu là 30 giây sau thời điểm cướp thành. Cùng chủ thì không đặt lại mốc. Mất thành thì `next_gold_at = 0`.

```json
{
  "server_time": 1762800030,
  "elapsed_sec": 30,
  "remaining_sec": 14100,
  "teams": [
    {
      "team_id": 0,
      "wood": 30,
      "stone": 0,
      "iron": 0,
      "gold": 5,
      "delta": {"wood": 30, "stone": 0, "iron": 0, "gold": 5}
    }
  ]
}
```

`wood`, `stone`, `iron`, `gold` ngoài `delta` là tổng sau khi cộng. Đội không có thành viên không có trong `teams`.

---

## MATCH_RESULT

Không có lệnh client. Cùng vòng tick, khi `now >= end_time`.

Ghi `is_running = 0`, mọi `Team.is_ready = 0`, mọi session `STATE_IN_GAME` về `STATE_IN_TEAM`. Sau đó router từ chối các lệnh yêu cầu trận đang chạy.

Hạng chỉ các đội `member_count > 0`. So vàng, rồi sắt, rồi đá, rồi gỗ. Hai đội bằng cả bốn thì cùng `rank`. Đội khác điểm tiếp theo nhận `rank` bằng vị trí 1-based của mình, nên hai đội hạng 1 thì đội sau là hạng 3.

Broadcast tới các thành viên của Lobby có trận kết thúc:

```json
{
  "rankings": [
    {
      "rank": 1,
      "team_id": 1,
      "team_name": "B",
      "gold": 40,
      "iron": 20,
      "stone": 15,
      "wood": 90
    }
  ]
}
```

---

## Việc đội khác phải khớp

- TV2 gán `Team.team_id`, `Team.lobby_id`, `session->team_id` và `session->lobby_id` nhất quán. Team ID duy nhất toàn server; state trận được tra cứu theo Lobby.
- TV2 cập nhật `Team.is_ready` từ trạng thái Ready của từng thành viên. Chỉ chủ Lobby được gọi `START_GAME`; người chơi chưa thuộc team sẽ khiến Lobby chưa đủ điều kiện start.
- TV4 khi đổi chủ thành gọi `economy_on_castle_owner(lobby_id, castle_id, team_id)` trong lúc đang giữ `state_mutex`. `castle_id` là 1..3. Trả thành về trung lập thì gọi với `-1`. Gắn tường và bắn thì trừ `Team.stock[]`.
- TV4 thay thân `combat_prepare_castles`, `handle_castle_question`, `handle_castle_answer`.
