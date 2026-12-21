# `terminal` 패키지 기능 개선 구현 계획서

본 문서는 `todo` TUI 앱 개발 과정에서 도출된 기능 추가 제안서를 현재 `terminal` 저장소 코드(`src/`, `native/`, `docs/`)와 대조·검토하고, Avocet 언어 및 컴파일러 제약(`E4017` 등)을 반영한 단계별 구현 계획을 정의한다.

> **작성 기준**: 현재 패키지 버전 `0.1.0` (`Avocet.toml`, `src/tui/widget.avo`, `src/tui/app.avo`, `src/tui/buffer.avo`, `src/event.avo`, `src/clipboard.avo`, `native/terminal_native.c`).  
> **문서 성격**: 코드 변경 전 아키텍처·API·트레이드오프·검증 기준을 확정하기 위한 구현 계획서.

---

## 1. 제안서 검토 및 현재 코드베이스 대조 (Gap Analysis)

제안서의 각 요구사항을 실제 구현과 대조한 결과, **이미 존재하는 기반 기능**을 재사용하고 **실제로 누락된 부분**에만 집중하는 것이 가장 단순하고 안전하다.

| 제안 항목 | 현재 코드 상태 (검증 완료) | 실제 부족한 부분 (구현 대상) |
| :--- | :--- | :--- |
| **1. `TextArea` 멀티라인 입력** | `render_text_input`([widget.avo](../src/tui/widget.avo))이 단일 행(`height = 1`)만 렌더링함. 별도 `TextArea` 없음 | `\r\n → \n` 정규화, 다중 행 렌더링, 줄 간/페이지 이동, 세로·가로 자동 스크롤, 하드웨어 커서 `(x, y)` 배치, 선택적 줄 번호, `WrapMode` 지원, 마우스 클릭/휠 연동 |
| **2. 편집·이동·블록 선택·클립보드** | `TextInputState.selection_start: i64?` 필드와 역상(reverse) 선택 렌더링, `text_input_selected_text`, 내부 `remove_selection`은 **이미 존재**함. `clipboard.get_text/set_text` 및 `set_text_osc52`도 구현 완료 | 단어 단위 이동/삭제, `Home`/`End`/문서 시작·끝 이동, 키보드 선택(`Shift+*`, `Ctrl+Shift+*`, `Ctrl+A`, 선택 해제), 마우스 드래그/더블·트리플클릭 선택, 클립보드 연동 헬퍼, Undo/Redo(선택) |
| **3. 마우스 클릭-투-포커스 및 상호작용** | `focus_set(order, id)`, `hit_test(hits, pos)`(Z-order), `event.MouseEvent.click_count`(네이티브 `at_record_click`, 400ms 기준)가 **이미 존재**함 | `app.dispatch_click`([app.avo](../src/tui/app.avo))이 `Button`/`Checkbox`/`Tabs` 메시지 라우팅만 수행. `Focusable` 클릭 자동 포커스 전환, `TextInput`/`TextArea` 좌표→문자 인덱스 변환, `List`/`Table` 클릭·휠 헬퍼, `Modal` 외부 클릭 처리 부재 |
| **4. 표시·스크롤 위젯 보강** | `Paragraph`에 `scroll_offset: i64 = 0`(세로 스크롤)과 `WrapMode`(`NoWrap`/`Word`/`Char`)가 **이미 존재**함 | 가로 스크롤(`scroll_x`), 줄 수 조회/스크롤 클램프 헬퍼, 스크롤바 표시 옵션, 한 줄 다중 스타일(`Span`/`RichLine`), 목록 선택 클램프/키 유지 헬퍼, 선택적 `Tree` 위젯 |
| **5. 모달 포커스 스코핑 & 키 정규화** | `Modal` 렌더링 시 `hit_message`가 내부 자식만 탐색. Kitty 프로토콜과 Windows `ReadConsoleInputW`는 대부분의 수식 키 조합을 전달함 | `Modal` 오픈 시 `RenderResult.hits`에 배경 `Focusable`이 함께 남아 `hit_test`가 배경으로 샐 수 있음. `FocusOrder` 모달 스코핑 헬퍼 부재. **POSIX vs Windows 키 디코딩 불일치 확인**(아래 1.1 참고) |

### 1.1. 네이티브 키 이벤트 디코딩 점검 결과 ([native/terminal_native.c](../native/terminal_native.c))

코드 점검에서 확인된 실제 플랫폼 간 차이:

- **이미 양쪽 플랫폼에서 정상 동작하는 조합**:
  - `Ctrl+Left` / `Ctrl+Right`, `Ctrl+Shift+Left` / `Ctrl+Shift+Right`, `Shift+Home` / `Shift+End`, `Ctrl+Home` / `Ctrl+End`: POSIX는 CSI `1;mod` 파라미터(`at_xterm_mod_flags`)로, Windows는 `at_win32_fill_modifiers`로 수식 키 플래그를 채움.
  - Kitty 프로토콜 활성 시 `Shift+Enter`(`CSI 13;2u`)와 `Ctrl+Backspace`(`CSI 127;5u`)는 수식 키가 보존됨.
- **실제 불일치가 존재하는 조합**:
  1. **`0x0A` (`Ctrl+J` vs `Enter`)**: POSIX([terminal_native.c:1791](../native/terminal_native.c#L1791))는 `b0 == '\r' || b0 == '\n'`을 모두 `AT_KEY_ENTER`(수식 키 없음)로 매핑하는 반면, Windows([terminal_native.c:2033](../native/terminal_native.c#L2033))는 `VK_RETURN`만 `AT_KEY_ENTER`이고 `Ctrl+J`(`0x0A` + `ctrl`)는 `KeyCode.Char("j")`로 반환함.
  2. **`0x08` vs `0x7F` (`Backspace` vs `Ctrl+Backspace`)**: 비-Kitty POSIX 터미널([terminal_native.c:1800](../native/terminal_native.c#L1800))은 `0x7F`와 `0x08`을 모두 수식 키 없는 `AT_KEY_BACKSPACE`로 매핑해 `Ctrl+Backspace`/`Ctrl+H`를 구분할 수 없음.

### 1.2. 준수해야 할 Avocet 설계 제약

[README.md §11](../README.md#11-현재-제약-사항-및-미구현미검증-항목-known-limitations--unverified-scope) 및 [docs/api-guide.md §4](api-guide.md#4-avocet-환경-사용-시-주의사항)의 제약을 모든 신규 API에 동일하게 적용한다.

1. **클로저/고차 함수 콜백 지양 (`E4017`)**: `Buffer`, `Frame`, `Node<Msg>` 등 복합 힙 타입을 주고받는 `fn(...) -> ...` 필드는 네이티브 컴파일에서 `E4017`을 유발한다. 새 위젯의 키/마우스 처리 헬퍼는 **값 변환 순수 함수(`state -> state`)** 또는 **열거형 결과 반환** 형태로 설계한다.
2. **열거형 비교는 `match` 사용**: 사용자 정의 `enum`에 `==` 연산자를 사용하지 않는다.
3. **`mut` 파라미터 제약**: 호출 측이 구조체 필드를 직접 `mut`로 넘길 수 없으므로, 상태 갱신 함수는 불변 값 반환(MVS) 스타일을 유지한다.
4. **불변식·사전 조건 계약 유지**: 커서 인덱스, 스크롤 오프셋, 범위 등은 `invariant`와 `requires`로 비음수 및 유효 범위를 보장한다.
5. **기존 API 하위 호환성**: 기존 `TextInputState`, `Paragraph`, `ListItem`, `Modal`, `dispatch_click`의 시그니처와 동작을 깨지 않는 증분 확장을 우선한다.

---

## 2. 구현 원칙 및 우선순위 재배치

제안서의 우선순위(높음: `TextArea` → 블록 선택/클립보드 → 마우스 포커스/커서 배치)를 존중하되, 코드 중복을 피하기 위해 **공통 텍스트 편집 코어를 먼저 구축**하고 `TextArea`가 이를 공유하도록 배치한다.

| 단계 | 목표 | 우선순위 | 주요 변경 파일 |
| :--- | :--- | :--- | :--- |
| **Phase 1** | 공통 텍스트 편집/선택 코어 + `TextInput` 편집·선택·클립보드 보강 | 높음 | `src/tui/widget.avo` |
| **Phase 2** | `TextArea` 멀티라인 입력 위젯 | 높음 | `src/tui/widget.avo`, `src/tui/app.avo` |
| **Phase 3** | 마우스 클릭-투-포커스, 좌표→커서 배치, `List`/`Table` 마우스, `Modal` 포커스 스코핑 | 높음 | `src/tui/widget.avo`, `src/tui/app.avo` |
| **Phase 4** | 표시·스크롤 위젯 보강 (`Paragraph` 스크롤 확장, `Span`/`RichLine`, `Tree`) | 중간~낮음 | `src/tui/widget.avo`, `src/tui/buffer.avo` |
| **Phase 5** | Undo/Redo(선택) 및 키 이벤트 정규화·지원 매트릭스 문서화 | 낮음 | `src/tui/widget.avo`, `native/terminal_native.c`, `docs/api-guide.md` |

---

## 3. 단계별 상세 구현 계획

### Phase 1: 공통 텍스트 편집/선택 코어 + `TextInput` 보강

**목표**: `TextInput`과 이후 `TextArea`가 공유할 문자·단어·선택·클립보드 헬퍼를 추가하고, `TextInput`에서 키보드/마우스 기반 블록 선택과 단어 단위 편집을 완결한다.

1. **공통 내부 유틸리티 (`src/tui/widget.avo`)**
   - `normalize_newlines(text: str) -> str`: `\r\n` 및 단독 `\r`을 `\n`으로 정규화.
   - `is_word_char(ch: str) -> bool`: ASCII 영숫자/`_` 및 한글/CJK 등 비공백·비구두점 판별.
   - `find_word_left(chars: [str], cursor: i64) -> i64` / `find_word_right(chars: [str], cursor: i64) -> i64`: 단어 단위 이동·삭제·더블클릭 선택에서 공통 재사용.
   - `word_bounds_at(chars: [str], pos: i64) -> (i64, i64)`: 더블클릭 시 해당 위치의 단어 범위 계산.
   - `col_to_char_index(chars: [str], start_idx: i64, rel_col: i64) -> i64`: `buffer.display_width`를 반영해 화면 상대 열 좌표를 UTF-8 문자 인덱스로 변환(전각 문자 왼쪽/오른쪽 절반 클릭 처리 포함).

2. **`TextInput` 공개 헬퍼 추가 (`src/tui/widget.avo`)**
   - **이동**:
     - `text_input_move_home(state) -> TextInputState`
     - `text_input_move_end(state) -> TextInputState`
     - `text_input_move_word_left(state) -> TextInputState`
     - `text_input_move_word_right(state) -> TextInputState`
   - **삭제**:
     - `text_input_delete_word_left(state) -> TextInputState` (선택 영역이 있으면 선택 영역 삭제 우선)
     - `text_input_delete_word_right(state) -> TextInputState` (선택 영역이 있으면 선택 영역 삭제 우선)
   - **선택(Selection)**:
     - 내부 헬퍼 `ensure_selection_anchor(state) -> i64` (기존 `selection_start`가 있으면 유지, 없으면 현재 `cursor`)
     - `text_input_select_left(state)`, `text_input_select_right(state)`
     - `text_input_select_word_left(state)`, `text_input_select_word_right(state)`
     - `text_input_select_home(state)`, `text_input_select_end(state)`
     - `text_input_select_all(state)`
     - `text_input_clear_selection(state)`
     - `text_input_set_cursor(state, pos: i64, extend_selection: bool) -> TextInputState`
     - `text_input_select_word_at(state, pos: i64) -> TextInputState` (더블클릭)
   - **편집/클립보드 연동**:
     - `text_input_cut(state) -> (TextInputState, str?)` — 순수 상태 분리로 단위 테스트 용이하게 설계.
     - `text_input_copy_to_clipboard(state) -> Result<bool, error.TerminalError>` — 선택 텍스트가 있으면 `clipboard.set_text` 호출.
     - `text_input_cut_to_clipboard(state) -> Result<TextInputState, error.TerminalError>`
     - `text_input_paste_from_clipboard(state) -> Result<TextInputState, error.TerminalError>` — 단일 행이므로 `\r\n`/`\n`을 공백 치환 또는 제거할지 옵션 제공(기본: 제거 또는 공백 치환; 아래 5장 참고).
   - **키 이벤트 라우팅 헬퍼**:
     - `text_input_handle_key(state: TextInputState, key: event.KeyEvent) -> TextInputState` (또는 변경 여부/처리 여부를 포함한 `EditOutcome<TextInputState>` 구조체)

> **참고**: `TextInput`이 `clipboard` 모듈을 참조하게 되면 `widget.avo`의 의존성이 늘어날 수 있다. 단순성을 유지하려면 `widget.avo`에는 순수 상태 함수(`text_input_selected_text`, `text_input_cut`, `text_input_insert`)만 두고, OS 클립보드 호출은 `tui.app` 또는 별도 얇은 헬퍼로 분리하는 것을 기본안으로 한다.

**성공 기준 (Phase 1)**:

- 한글·영문·이모지 혼합 문자열에서 단어 이동/삭제, `Shift+화살표`/`Shift+Home`/`Shift+End`/`Ctrl+A` 선택 확장·해제, 선택 영역 치환이 문자 경계를 깨지 않고 동작한다.
- `avocet test`로 모든 순수 헬퍼가 검증된다.

---

### Phase 2: `TextArea` 멀티라인 입력 위젯

**목표**: 앱별로 중복 구현하던 멀티라인 에디터를 `terminal.tui.widget`의 정식 위젯으로 제공한다.

1. **데이터 모델 (`src/tui/widget.avo`)**

   ```avocet
   pub struct TextAreaState {
       pub value: str = ""
       pub cursor: i64 = 0                  // 전체 UTF-8 문자 인덱스 (단일 진실 공급원)
       pub scroll_row: i64 = 0              // 세로 스크롤 시작 시각/논리 행
       pub scroll_col: i64 = 0              // 가로 스크롤 시작 표시 폭 (NoWrap 시)
       pub desired_col: i64? = none         // Up/Down 연속 이동 시 목표 표시 폭 유지
       pub placeholder: str = ""
       pub focused: bool = false
       pub selection_start: i64? = none     // 전체 문자 인덱스 기준 앵커
       pub show_line_numbers: bool = false
       pub wrap: WrapMode = WrapMode.Word
       invariant cursor >= 0 and scroll_row >= 0 and scroll_col >= 0
   }
   ```

   - **설계 근거**: 내부 상태를 `lines: [str]`와 `cursor_row`/`cursor_col`로 이중 저장하지 않고 `value: str` + `cursor: i64` 단일 진실 공급원으로 유지하면, `TextInputState`와 선택/편집 로직을 100% 공유하고 `\n` 삽입·삭제 시 불일치 버그가 발생하지 않는다. (성능상 매우 큰 문서가 필요해질 경우 추후 행 캐시를 별도 검토한다.)

2. **좌표 변환 및 레이아웃 헬퍼**
   - `line_starts(chars: [str]) -> [i64]`: 각 논리 행의 시작 문자 인덱스.
   - `char_to_line_col(value: str, char_idx: i64) -> (i64, i64)`: 문자 인덱스 → `(row, col_display_width)` (또는 `(row, col_char_idx)`).
   - `build_visual_lines(value: str, text_width: i64, wrap: WrapMode) -> [VisualLine]`: 각 시각 행이 원본 문자 인덱스 범위 `[start_char, end_char)`와 논리 행 번호(줄 번호 표시용)를 보관하도록 구성.
   - **이점**: `WrapMode.Word`/`Char`/`NoWrap` 모두에서 커서 위치 계산, 역상 블록 선택, 마우스 클릭 좌표→문자 인덱스 변환이 **단일 시각 행 매핑 테이블**로 정확하게 일치한다.

3. **렌더링 (`render_text_area`)**
   - `Node.TextArea(TextAreaState, style.Style)` 및 빌더 `pub fn text_area<Msg>(state: TextAreaState, s: style.Style = style.Style {}) -> Node<Msg>` 추가.
   - `infer_child_constraint`: `Node.TextArea`는 세로·가로 모두 `layout.Constraint.Fill(1)` 반환(단일 행 `TextInput`과 다름).
   - `show_line_numbers == true`이면 왼쪽에 줄 번호 거터(gutter) 영역을 확보(예: 최대 행 번호 자릿수 + 1칸 여백, `style.dim`).
   - `scroll_row` / `scroll_col`을 커서 위치가 뷰포트 `[0, height)` / `[0, text_width)` 안에 들어오도록 클램프하여 계산.
   - 선택 범위 `[sel_lo, sel_hi)`에 속하는 모든 시각 행 셀을 `style.reverse(s)`로 렌더링(개행으로 끝나는 행의 선택 표시도 일관 처리).
   - `focused == true`일 때 하드웨어 커서 `geometry.Position(cursor_x, cursor_y)`를 `RenderResult.cursor`로 반환.

4. **편집·이동·선택·스크롤 공개 API**
   - `TextInput`과 대칭인 함수군 제공:
     - `text_area_insert(state, text)` (`normalize_newlines` 적용)
     - `text_area_newline(state)` (`"\n"` 삽입)
     - `text_area_backspace(state)`, `text_area_delete(state)`
     - `text_area_delete_word_left(state)`, `text_area_delete_word_right(state)`
     - `text_area_move_left/right/up/down(state)` (`desired_col` 유지)
     - `text_area_move_home/end(state)` (줄 시작/끝), `text_area_move_doc_start/end(state)` (`Ctrl+Home`/`Ctrl+End`)
     - `text_area_move_page_up/down(state, viewport_height: i64)`
     - `text_area_move_word_left/right(state)`
     - `text_area_select_*` (위 이동 함수들의 `Shift` 확장 버전 + `select_all` + `clear_selection`)
     - `text_area_selected_text(state) -> str?`
     - `text_area_scroll_by(state, delta_rows: i64) -> TextAreaState`
     - `text_area_pos_to_cursor(state, area: geometry.Rect, pos: geometry.Position) -> i64?` (마우스 클릭/드래그용)
     - `text_area_ensure_cursor_visible(state, area: geometry.Rect) -> TextAreaState`

**성공 기준 (Phase 2)**:

- `\r\n` 텍스트 삽입 시 `\n`으로 정규화된다.
- 한글 전각 문자가 섞인 멀티라인·자동 줄바꿈(`WrapMode.Word`/`Char`) 상태에서 `Up`/`Down`/`Home`/`End`/`PageUp`/`PageDown` 및 하드웨어 커서 `(x, y)`가 정확히 일치한다.
- 다중 행 역상 선택 렌더링 및 일괄 삭제·치환이 동작한다.
- 마우스 클릭 좌표가 줄 번호 거터 너비와 `scroll_row`/`scroll_col`을 반영해 정확한 문자 인덱스로 매핑된다.

---

### Phase 3: 마우스 기반 포커스 이동·상호작용 및 모달 스코핑

**목표**: 폼, 목록, 모달 화면에서 마우스 클릭·드래그·휠 조작이 자연스럽게 동작하도록 `tui.widget`과 `tui.app`의 라우팅을 보강한다.

1. **`RenderResult` 확장 및 클릭-투-포커스**
   - `RenderResult`에 위젯 영역 정보(선택적) 또는 기존 `hits: [HitRegion]`을 활용:
     - `Modal` 렌더링 시 `dialog` 외부 전체에 대한 **차단/배경 히트 영역**을 기록하고, `Modal`이 열려 있을 때는 배경의 `HitRegion`이 최종 `hit_test`에서 선택되지 않도록 `hits`를 초기화(또는 `Modal` 내부 자식만 추가)한다.
     - `app.dispatch_focus(hits: [widget.HitRegion], order: widget.FocusOrder, ev: event.Event) -> widget.FocusOrder` 추가: 좌클릭(`MouseEventKind.Down(Left)`) 시 `hit_test(hits, pos)` 결과로 `focus_set`을 수행.
     - 기존 `app.dispatch_click`은 시그니처와 동작을 그대로 유지해 하위 호환성을 보장한다.

2. **입력 위젯 마우스 선택 (클릭·드래그·더블/트리플클릭)**
   - `TextInput` / `TextArea`에 대한 마우스 이벤트 상태 전이 헬퍼:
     - `Down(Left)` (`click_count == 1`): 커서 이동 + 선택 해제(`Shift` 동시 입력 시 선택 확장)
     - `Down(Left)` (`click_count == 2`): 단어 선택(`word_bounds_at`)
     - `Down(Left)` (`click_count >= 3`): 줄 선택(`TextArea`: 해당 논리 행 전체, `TextInput`: 전체)
     - `Drag(Left)`: `selection_start` 앵커를 유지한 채 현재 포인터 위치로 커서 이동
     - `ScrollUp` / `ScrollDown`: `TextArea`의 `scroll_row` 이동
   - `native/terminal_native.c`의 `at_record_click`이 이미 `click_count`를 증가시키므로 별도 네이티브 수정 없이 2·3연속 클릭을 감지할 수 있다.

3. **`List` / `Table` 마우스 및 상태 편의 헬퍼**
   - `list_clamp_selection(state: ListState, item_count: i64) -> ListState` — 목록 길이 감소 시 `selected`와 `scroll_offset`을 안전 범위로 보정.
   - `table_clamp_selection(state: TableState, row_count: i64) -> TableState`
   - `list_scroll_by(state: ListState, item_count: i64, delta: i64) -> ListState`
   - `table_scroll_by(state: TableState, row_count: i64, delta: i64) -> TableState`
   - `hit_list_index(area: geometry.Rect, state: ListState, item_count: i64, pos: geometry.Position) -> i64?`
   - `hit_table_row(area: geometry.Rect, state: TableState, row_count: i64, pos: geometry.Position) -> i64?`

4. **모달 포커스 스코핑 및 외부 클릭 처리**
   - `Modal` 구조체에 `close_on_backdrop: bool = false` 옵션을 검토하거나, 별도 `hit_modal_backdrop(area: Rect, spec: Modal, pos: Position) -> bool` 헬퍼를 제공해 기존 `Modal` 구조체 리터럴 호환성을 100% 유지.
   - `focus_scope(order: FocusOrder, allowed_ids: [FocusId]) -> FocusOrder` 헬퍼로 모달 내부 `FocusId`만 `Tab` / `Shift+Tab` 순환하도록 제한.

**성공 기준 (Phase 3)**:

- `Focusable` 영역 클릭 시 `FocusOrder.active`가 자동 전환된다.
- `Modal`이 열린 상태에서 배경의 `Focusable` 히트 영역이 선택되지 않으며, `Tab`/`Shift+Tab`이 모달 내부로 스코핑된다.
- `List`/`Table` 클릭 행 인덱스 매핑 및 길이 변경 후 선택 클램프가 단위 테스트로 검증된다.

---

### Phase 4: 표시·스크롤 위젯 보강 (`Paragraph` / `Span`·`RichLine` / `Tree`)

**목표**: 긴 마크다운 메모·로그·트리 구조의 가독성과 조작성을 높인다.

1. **`Paragraph` 스크롤 보강**
   - 기존 `scroll_offset: i64 = 0`(세로)에 더해 `scroll_x: i64 = 0` 기본값 필드 추가(`NoWrap` 모드에서 가로 스크롤 지원).
   - `paragraph_line_count(spec: Paragraph, width: i64) -> i64`: 래핑 기준 총 시각 행 수 계산.
   - `paragraph_scroll_by(spec: Paragraph, width: i64, height: i64, delta_rows: i64) -> Paragraph`: 유효 범위 `[0, max(0, total - height)]` 내 클램프.
   - 선택적 우측 1열 세로 스크롤바 표시 옵션(`show_scrollbar: bool = false`).

2. **한 줄 다중 스타일 (`Span` / `RichLine`)**
   - 신규 타입:

     ```avocet
     pub struct Span {
         pub text: str
         pub style: style.Style = style.Style {}
     }
     pub struct RichLine {
         pub spans: [Span] = []
     }
     ```

   - `render_rich_line(buf: mut buffer.Buffer, col: i64, row: i64, line: RichLine, max_width: i64) -> i64`
   - `Node.RichParagraph([RichLine], geometry.Alignment, i64)` 또는 `rich_text(spans)` 빌더 추가.
   - 기존 `Paragraph`, `ListItem`은 변경하지 않고 별도 `RichListItem` / `rich_list` 또는 선택 필드를 둬 기존 코드 호환성을 유지.

3. **선택적 `Tree` 위젯 (낮은 우선순위)**
   - Avocet에서 재귀 `struct` 대신 평탄화(`depth: i64`, `expanded: bool`, `has_children: bool`, `label: str`)된 `TreeItem` 배열 기반으로 설계하면 MVS/렌더링이 단순하고 빠르다.
   - `ListState`와 동일한 `selected`/`scroll_offset` 및 클램프 규칙을 재사용.

**성공 기준 (Phase 4)**:

- 긴 텍스트가 `Paragraph`에서 세로·가로 스크롤되고 범위 밖으로 넘치지 않는다.
- 한 줄 안에 서로 다른 스타일(제목, 인라인 코드, 강조, 체크박스)이 폭 계산 오류 없이 렌더링된다.

---

### Phase 5: 실행 취소/다시 실행(Undo/Redo) 및 키 이벤트 정규화

1. **Undo/Redo (선택)**
   - 별도 `EditHistory` 구조체로 분리하여 `TextInputState`/`TextAreaState`의 메모리 부담을 최소화한다.
   - 스냅샷 상한(예: `max_entries: i64 = 100`)을 두고 `(value, cursor, selection_start)`를 저장.
   - `history_push`, `history_undo`, `history_redo` 순수 함수로 제공.

2. **Windows / POSIX 키 이벤트 정규화 및 지원 매트릭스 문서화**
   - [docs/api-guide.md](api-guide.md)에 OS·터미널(Windows Console / POSIX 레거시 / POSIX Kitty)별 주요 키 조합 매트릭스를 명시.
   - **결정 필요 항목**:
     - POSIX에서 `0x0A`를 `AT_KEY_ENTER`로 유지할지, `Ctrl+J`(`KeyCode.Char("j") + ctrl`)로 분리할지 결정. (파이프/리디렉션 입력이나 기존 테스트가 `\n`을 `Enter`로 기대할 수 있으므로 무조건 변경하지 않는다.)
     - 비-Kitty POSIX에서 `0x08`을 `Ctrl+Backspace`로 해석할지(일부 구형 터미널은 일반 `Backspace`로 `0x08` 전송) 여부 결정.

---

## 4. 검증 전략

각 Phase 완료 시 다음 순서로 **가장 좁은 범위부터** 검증한다.

1. **네이티브 C 심 변경 시** (Phase 5 해당 시에만):
   - Windows: `native\build.bat`
   - Linux: `./native/build.sh`
2. **타입·계약 검사 및 인라인 단위 테스트**:
   - `avocet check`
   - `avocet test`
   - 필수 테스트 케이스:
     - 한글/전각/결합문자 혼합 텍스트의 표시 폭↔문자 인덱스 왕복 변환
     - `\r\n → \n` 정규화, 다중 행 선택·삭제·치환
     - `TextArea`의 `WrapMode.Word`/`Char`/`NoWrap` 별 커서 이동 및 `desired_col` 유지
     - `scroll_row`/`scroll_col` 클램프 및 하드웨어 커서 `(x, y)` 좌표 정확도
     - `Modal` 오픈 시 배경 `Focusable` 차단 및 `Tab` 스코핑
     - `List`/`Table` 길이 축소 시 선택 인덱스 클램프
3. **수동/실환경 스모크 테스트**:
   - 실제 터미널(Windows Terminal, Linux PTY)에서 `examples/tui_app` 또는 `TextArea` 데모로 한글 IME 입력, 마우스 드래그/더블클릭/휠, 리사이즈, 모달 전환 확인.
   - 실행 환경 제약으로 검증되지 못한 플랫폼 경로는 최종 보고 및 `README.md §11.2`에 명시.

---

## 5. 구현 전 결정이 필요한 사항 (Open Questions / Trade-offs)

구현에 착수하기 전 아래 항목의 방향을 확인하면 재작업을 줄일 수 있다.

1. **`TextInput` 붙여넣기 시 개행 처리**: 클립보드 텍스트에 `\n`이 포함된 경우 (a) 개행 제거, (b) 공백 `" "` 치환 중 어떤 기본 동작을 원하는지.
2. **클립보드 연동 함수 위치**: `tui.widget`을 순수 상태 모듈로 유지하고 클립보드 I/O 헬퍼는 `tui.app`에 둘지, `tui.widget`에서 `clipboard`를 직접 import할지.
3. **`TextArea` 상태 표현**: 계획안(단일 진실 공급원 `value: str + cursor: i64`)은 구현이 단순하고 버그가 적으나, 수만 줄 이상의 초대형 파일 편집이 목표라면 행 배열(`lines: [str]`) 또는 갭 버퍼를 별도 검토해야 한다.
4. **POSIX `0x0A` 정규화 여부**: `0x0A`를 `Ctrl+J`로 변경하면 Windows와 일관되지만, `\n`을 `Enter`로 기대하는 기존 입력/테스트에 영향을 줄 수 있다.
5. **`Modal` 외부 클릭 닫기**: `Modal` 구조체에 `close_on_backdrop: bool`을 추가할지(기존 구조체는 기본값 덕분에 호환), 별도 `hit_modal_backdrop` 헬퍼만 제공할지.
6. **Phase 4/5 범위 우선순위**: `Tree` 위젯과 Undo/Redo를 1차 릴리즈에 포함할지, `Phase 1~3` 완료 후 별도 마일스톤으로 분리할지.
