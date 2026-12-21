# terminal API 사용자 설명서

`terminal`은 Avocet 언어 환경에서 **Linux**와 **Windows**를 모두 지원하는 크로스 플랫폼 고급 터미널 입출력 및 고수준 TUI 프레임워크 라이브러리입니다.\
이 문서는 패키지 설치부터 저수준 터미널 제어, 입력 이벤트·클립보드, 레이아웃·더블 버퍼링, 선언적 위젯과 MVU 앱 런타임까지 모든 공개 API의 사용법을 설명합니다.

---

## 1. 시작하기 (Quick Start)

### 1.1. 네이티브 C 심 빌드 및 의존성 추가

`terminal`은 `Avocet.toml`의 `[native]` 설정을 통해 네이티브 C 심 라이브러리를 전이적으로 링크합니다. 먼저 `terminal` 저장소에서 플랫폼별 공유 라이브러리를 빌드하세요.

```bash
# Linux
./native/build.sh

# Windows (MSVC 또는 MinGW)
native\build.bat
```

사용할 애플리케이션의 `Avocet.toml`에 로컬 경로 의존성을 추가합니다.

```toml
[package]
name = "my-tui-app"
version = "0.1.1"
edition = "2026"

[dependencies]
terminal = { path = "../terminal" }
```

### 1.2. 모듈 임포트 규칙

패키지 이름의 하이픈(`-`)은 Avocet 모듈 경로에서 밑줄(`_`)로 정규화됩니다.

```avocet
use terminal as terminal_lib
use terminal.error as error
use terminal.geometry as geometry
use terminal.style as style
use terminal.terminal as terminal
use terminal.cursor as cursor
use terminal.event as event
use terminal.clipboard as clipboard
use terminal.tui.layout as layout
use terminal.tui.buffer as buffer
use terminal.tui.widget as ui
use terminal.tui.app as app
```

### 1.3. 빠른 예제 1 — 저수준 터미널 제어

```avocet
use terminal.cursor as cursor
use terminal.error as error
use terminal.event as event
use terminal.style as style
use terminal.terminal as terminal

fn run() -> Result<(), error.TerminalError> {
    let mut term = terminal.enter_raw()?
    defer terminal.restore(term) // 에러 반환·조기 종료 시에도 터미널 상태 자동 복원

    terminal.enter_alternate_screen(term)?
    cursor.hide(term)?
    terminal.clear(term, terminal.ClearMode.All)?

    let sz = terminal.size(term)?
    let accent = style.bold(style.fg(style.default_style(), style.Color.Rgb(80, 220, 160)))
    cursor.move_to(term, 2, 1)?
    terminal.write_styled(term, "Hello Avocet ({sz.cols}x{sz.rows}) — 'q'로 종료", accent)?
    terminal.flush(term)?

    let mut running = true
    while running {
        match event.read(term)? {
            event.Event.Key(k) => match k.code {
                event.KeyCode.Char("q") => {
                    running = false
                }
                event.KeyCode.Esc => {
                    running = false
                }
                _ => {}
            }
            _ => {}
        }
    }
    return Ok(())
}

pub fn main() -> i32 {
    match run() {
        Ok(_) => return 0
        Err(err) => {
            std.io.eprintln("error: {err}")
            return 1
        }
    }
}
```

### 1.4. 빠른 예제 2 — 선언적 MVU TUI 앱

```avocet
use terminal.error as error
use terminal.event as event
use terminal.tui.app as app
use terminal.tui.widget as ui

enum Msg {
    Inc
    Dec
    Quit
}

fn update(count: i64, msg: Msg) -> app.Transition<i64> {
    match msg {
        Msg.Inc => return app.Transition.Continue(count + 1)
        Msg.Dec => return app.Transition.Continue(count - 1)
        Msg.Quit => return app.Transition.Exit(count)
    }
}

fn view(count: i64) -> ui.Node<Msg> {
    return ui.block(
        Some("Counter"),
        ui.column([
            ui.text("Count: {count}"),
            ui.row([
                ui.button("-", Msg.Dec),
                ui.button("+", Msg.Inc, true),
                ui.button("Quit", Msg.Quit)
            ])
        ])
    )
}

fn run() -> Result<(), error.TerminalError> {
    let mut sess = app.begin(app.AppConfig {})?
    defer app.end(sess)

    let mut count = 0
    let mut running = true
    while running {
        let tree = view(count)
        let _ = app.render_tree(sess, tree)?

        match app.next_event(sess)? {
            Some(ev) => {
                let key_msg = match ev {
                    event.Event.Key(k) => match k.code {
                        event.KeyCode.Char("+") => Some(Msg.Inc)
                        event.KeyCode.Char("-") => Some(Msg.Dec)
                        event.KeyCode.Char("q") => Some(Msg.Quit)
                        event.KeyCode.Esc => Some(Msg.Quit)
                        _ => none
                    }
                    _ => none
                }
                let msg = match key_msg {
                    Some(m) => Some(m)
                    none => app.dispatch_click(sess, tree, ev)
                }
                match msg {
                    Some(m) => match update(count, m) {
                        app.Transition.Continue(next) => {
                            count = next
                        }
                        app.Transition.Exit(_) => {
                            running = false
                        }
                    }
                    none => {}
                }
            }
            none => {}
        }
    }
    return Ok(())
}
```

---

## 2. 공개 모듈 구성

모든 좌표계는 **0-기반(좌상단 `(0, 0)`)**으로 통일되어 있습니다.

| 모듈 경로 | 역할 |
| :--- | :--- |
| `terminal` | 패키지 버전(`VERSION`, `version`) 및 실행 플랫폼 조회(`active_platform`) |
| `terminal.error` | `TerminalError`, `TerminalErrorKind`, `Display` 트레이트 및 에러 생성자 |
| `terminal.geometry` | `Position`, `Size`, `Rect`, `Padding`, `Margin`, `Alignment` 및 사각형 연산 |
| `terminal.style` | 16색/256색/TrueColor, 텍스트 속성(`Modifiers`), `Style`, Hex·ANSI 변환 및 제거 |
| `terminal.terminal` | Raw/Cooked 모드, `defer` 복원, 대체 화면, 크기 조회, 화면 지우기/스크롤, 텍스트·바이트 I/O |
| `terminal.cursor` | 커서 절대/상대 이동, 표시/숨김, 모양(`CursorShape`), 위치·상태 조회, 저장/복원 |
| `terminal.event` | 키보드(좌/우 수식 키 포함), 마우스(클릭·드래그·휠·더블클릭), 리사이즈, 포커스, Paste 이벤트 |
| `terminal.clipboard` | 시스템 클립보드(Win32/Wayland/X11) 및 터미널 OSC 52 읽기·쓰기 |
| `terminal.tui.layout` | `Constraint` 기반 2D 영역 분할(`split`, `inner`, `center`) |
| `terminal.tui.buffer` | 유니코드 표시 폭 계산, 줄바꿈/자르기, 셀 더블 버퍼, 최소 변경 차분 렌더러 |
| `terminal.tui.widget` | 선언적 위젯(`Node<Msg>`), 포커스 관리(`FocusOrder`), 히트 테스트, 클릭 메시지 디스패치 |
| `terminal.tui.app` | 세션 기반 MVU 및 즉시 모드 TUI 런타임(`Session`, `Transition`, `Frame`) |

---

## 3. 모듈별 API 레퍼런스

### 3.1. `terminal` (진입점)

- `pub const VERSION: str = "0.1.1"`
- `pub fn version() -> str` — 라이브러리 버전 문자열 반환
- `pub fn active_platform() -> terminal.Platform` — 현재 실행 OS(`Linux`, `Windows`, `Unknown`) 반환

---

### 3.2. `terminal.error`

모든 실패 가능한 터미널·이벤트·클립보드 API는 `Result<T, error.TerminalError>`를 반환합니다. `TerminalError`는 `Display`를 구현하므로 `"{err}"`로 바로 포매팅할 수 있습니다.

#### 타입

- `pub enum TerminalErrorKind`: `Io`, `NotATty`, `Unsupported`, `InvalidArgument`, `InvalidEncoding`, `ClipboardUnavailable`, `Platform`, `Interrupted`, `TimedOut`, `Other`
- `pub struct TerminalError`: `pub kind: TerminalErrorKind`, `pub message: str`
- `pub trait Display { fn show(self) -> str }`

#### 생성자 함수

- `new(kind: TerminalErrorKind, message: str) -> TerminalError`
- `io(message: str)` / `not_a_tty(message: str)` / `unsupported(message: str)` / `invalid_argument(message: str)` / `invalid_encoding(message: str)` / `clipboard_unavailable(message: str)` / `platform(message: str)` / `interrupted(message: str)` / `timed_out(message: str)`

---

### 3.3. `terminal.geometry`

#### 타입 (모두 비음수 `invariant` 보장)

- `Position { pub col: i64 = 0, pub row: i64 = 0 }` (`col >= 0 and row >= 0`)
- `Size { pub cols: i64 = 0, pub rows: i64 = 0 }` (`cols >= 0 and rows >= 0`)
- `Rect { pub x: i64 = 0, pub y: i64 = 0, pub width: i64 = 0, pub height: i64 = 0 }`
- `Padding { pub top: i64 = 0, pub right: i64 = 0, pub bottom: i64 = 0, pub left: i64 = 0 }`
- `Margin { pub horizontal: i64 = 0, pub vertical: i64 = 0 }`
- `enum Alignment`: `Left`, `Center`, `Right`

#### 함수

- `position(col: i64, row: i64) -> Position` (`requires col >= 0 and row >= 0`)
- `size(cols: i64, rows: i64) -> Size` (`requires cols >= 0 and rows >= 0`)
- `rect(x: i64, y: i64, width: i64, height: i64) -> Rect` (`requires x >= 0 and y >= 0 and width >= 0 and height >= 0`)
- `rect_from_size(s: Size) -> Rect` — `(0, 0, s.cols, s.rows)` 생성
- `rect_area(r: Rect) -> i64` / `rect_is_empty(r: Rect) -> bool`
- `rect_contains(r: Rect, pos: Position) -> bool` — 반개구간 `[x, x+width) × [y, y+height)` 포함 판별
- `rect_intersect(a: Rect, b: Rect) -> Rect` / `rect_union(a: Rect, b: Rect) -> Rect`
- `padding_all(value: i64) -> Padding` / `padding_xy(horizontal: i64, vertical: i64) -> Padding`

---

### 3.4. `terminal.style`

#### 타입

- `enum Color`:
  - `Reset`
  - 기본 8색: `Black`, `Red`, `Green`, `Yellow`, `Blue`, `Magenta`, `Cyan`, `White`
  - 밝은 8색: `BrightBlack`, `BrightRed`, `BrightGreen`, `BrightYellow`, `BrightBlue`, `BrightMagenta`, `BrightCyan`, `BrightWhite`
  - 확장 색: `Ansi256(u8)`, `Rgb(u8, u8, u8)`
- `struct Modifiers`: `bold`, `dim`, `italic`, `underline`, `blink`, `reverse`, `hidden`, `strikethrough` (모두 `bool = false`)
- `struct Style`: `fg: Color = Color.Reset`, `bg: Color = Color.Reset`, `modifiers: Modifiers = Modifiers {}`
- `struct StyledText`: `text: str`, `style: Style = Style {}`

#### 함수

- 스타일 빌더(불변 값 반환):
  - `default_style() -> Style`
  - `fg(s: Style, color: Color) -> Style` / `bg(s: Style, color: Color) -> Style`
  - `with_modifiers(s: Style, modifiers: Modifiers) -> Style`
  - `bold(s)`, `dim(s)`, `italic(s)`, `underline(s)`, `blink(s)`, `reverse(s)`, `hidden(s)`, `strikethrough(s)`
  - `merge(base: Style, overlay: Style) -> Style` — `overlay`의 색상이 `Reset`이 아니면 덮어쓰고, 속성은 논리합(`or`)으로 결합
  - `styled(text: str, s: Style) -> StyledText`
- 색상 변환 및 ANSI 유틸리티:
  - `color_from_hex(hex: str) -> Color?` — `"#RRGGBB"`, `"RRGGBB"`, `"#RGB"`, `"RGB"` 파싱(대소문자 무관)
  - `rgb_to_ansi256(r: u8, g: u8, b: u8) -> u8` — xterm 256색 근사 인덱스 변환
  - `rgb_to_ansi16(r: u8, g: u8, b: u8) -> Color` — 최근접 ANSI 16색 변환
  - `to_ansi(s: Style) -> str` — SGR 이스케이프 시퀀스 생성(기본 스타일은 `""`)
  - `reset_ansi() -> str` — `"\x1b[0m"` 반환
  - `strip_ansi(text: str) -> str` — 문자열에서 CSI/OSC/ESC 시퀀스 제거

---

### 3.5. `terminal.terminal`

#### 주요 타입

- `enum Platform`: `Linux`, `Windows`, `Unknown`
- `enum ColorSupport`: `Unsupported`, `Ansi16`, `Ansi256`, `TrueColor`
- `enum TerminalMode`: `Cooked`, `Raw`
- `enum ClearMode`: `All`, `FromCursorDown`, `FromCursorUp`, `PurgeHistory`
- `enum LineClearMode`: `All`, `FromCursorRight`, `FromCursorLeft`
- `enum ScrollDirection`: `Up`, `Down`
- `struct Capabilities`: `platform`, `is_tty`, `color_support`, `supports_mouse`, `supports_bracketed_paste`, `supports_focus_events`, `supports_enhanced_keyboard`, `supports_synchronized_output`, `supports_osc52`
- `struct TerminalConfig`: `raw_mode = true`, `alternate_screen = false`, `hide_cursor = false`, `mouse_capture = false`, `bracketed_paste = false`, `focus_events = false`, `enhanced_keyboard = false`
- `struct Terminal`: 내부 세션 핸들을 보유하는 터미널 객체

#### 환경 조회 및 생명주기

- `platform() -> Platform`
- `is_tty() -> bool` (`is_stdin_tty() and is_stdout_tty()`)
- `is_stdin_tty() -> bool` / `is_stdout_tty() -> bool` / `is_stderr_tty() -> bool`
- `capabilities() -> Capabilities`
- `open() -> Result<Terminal, TerminalError>` — Cooked 모드로 세션 열기(비-TTY에서도 출력 버퍼 사용 가능)
- `enter_raw() -> Result<Terminal, TerminalError>` — Raw 모드로 세션 열기(비-TTY면 `NotATty` 반환)
- `open_with_config(config: TerminalConfig) -> Result<Terminal, TerminalError>` — 설정된 모드·화면 옵션을 한 번에 활성화
- `set_mode(term: mut Terminal, mode: TerminalMode) -> Result<(), TerminalError>`
- `restore(term: mut Terminal)` — 멱등(idempotent) 복원. 보류된 출력을 플러시하고 확장 키보드·포커스·Paste·마우스·커서 숨김·대체 화면·SGR·Raw 모드를 모두 원복합니다. **`defer terminal.restore(term)`와 반드시 함께 사용하세요.**
- `handle_id(term: Terminal) -> i64` — 내부 세션 ID 조회

#### 화면 크기 및 모드 토글

- `size(term: Terminal) -> Result<geometry.Size, TerminalError>`
- `enter_alternate_screen(term: mut Terminal)` / `leave_alternate_screen(term: mut Terminal)`
- `enable_mouse(term: mut Terminal)` / `disable_mouse(term: mut Terminal)` — SGR 1006 마우스 추적
- `enable_bracketed_paste(term: mut Terminal)` / `disable_bracketed_paste(term: mut Terminal)`
- `enable_focus_events(term: mut Terminal)` / `disable_focus_events(term: mut Terminal)`
- `enable_enhanced_keyboard(term: mut Terminal)` / `disable_enhanced_keyboard(term: mut Terminal)` — Linux에서 Kitty Keyboard Protocol(`CSI > 11 u`) 활성화(좌/우 수식 키 및 Release 이벤트)
- `begin_sync_update(term: mut Terminal)` / `end_sync_update(term: mut Terminal)` — DEC Mode 2026 동기화 출력

#### 텍스트·스타일 입출력 및 화면 제어
>
> 출력 함수는 내부 버퍼에 누적되므로 화면에 반영하려면 `flush(term)`을 호출하세요.

- 스타일 제어: `set_style(term, s)`, `reset_style(term)`, `set_fg(term, color)`, `set_bg(term, color)`
- 출력: `write_text(term, text)`, `write_line(term, text)` (Raw 모드에서는 `\r\n`), `write_styled(term, text, s)`, `write_styled_text(term, item)`, `write_bytes(term, bytes: [u8])`, `flush(term)`
- 기본 동기 입력(자동 플러시 포함): `read_char(term) -> Result<str?, TerminalError>`, `read_line(term) -> Result<str?, TerminalError>`, `read_password(term, prompt: str = "") -> Result<str?, TerminalError>` (에코 비활성화)
- 화면/줄 지우기 및 스크롤:
  - `clear(term, mode: ClearMode)` / `clear_line(term, mode: LineClearMode)`
  - `set_scroll_region(term, top: i64, bottom: i64)` (`requires top >= 0 and bottom >= top`) / `reset_scroll_region(term)`
  - `scroll(term, direction: ScrollDirection, lines: i64)` (`requires lines >= 0`)
  - `set_title(term, title: str)` / `bell(term)`

---

### 3.6. `terminal.cursor`

#### 타입

- `enum CursorShape`: `Default`, `Block`, `BlinkingBlock`, `Underline`, `BlinkingUnderline`, `Bar`, `BlinkingBar`
- `struct CursorState`: `position: geometry.Position`, `visible: bool`, `shape: CursorShape`

#### 함수 (모두 0-기반 좌표, `flush(term)` 호출 시 터미널 반영)

- 절대 이동: `move_to(term, col, row)`, `move_to_pos(term, pos)`, `move_to_column(term, col)`, `move_to_row(term, row)`
- 상대 이동: `move_up(term, rows)`, `move_down(term, rows)`, `move_left(term, cols)`, `move_right(term, cols)`, `move_to_next_line(term, lines)`, `move_to_prev_line(term, lines)`
- 표시·모양·저장: `show(term)`, `hide(term)`, `set_shape(term, shape)`, `save(term)`, `restore(term)`
- 조회: `position(term) -> Result<geometry.Position, TerminalError>`, `state(term) -> Result<CursorState, TerminalError>`

---

### 3.7. `terminal.event`

#### 타입

- `enum ModifierSide`: `Unpressed`, `Left`, `Right`, `Both`, `Unknown`
- `enum ModifierKey`: `LeftShift`, `RightShift`, `LeftCtrl`, `RightCtrl`, `LeftAlt`, `RightAlt`, `LeftMeta`, `RightMeta`
- `enum KeyCode`: `Char(str)`, `Modifier(ModifierKey)`, `Enter`, `Tab`, `BackTab`, `Esc`, `Backspace`, `Delete`, `Insert`, `Home`, `End`, `PageUp`, `PageDown`, `Up`, `Down`, `Left`, `Right`, `CapsLock`, `NumLock`, `ScrollLock`, `PrintScreen`, `Pause`, `Menu`, `Function(u8)`, `Null`, `Unknown`
- `struct KeyModifiers`: `shift`, `ctrl`, `alt`, `meta` (`bool`) 및 `shift_side`, `ctrl_side`, `alt_side`, `meta_side` (`ModifierSide`)
- `enum KeyEventKind`: `Press`, `Repeat`, `Release`
- `struct KeyEvent`: `code: KeyCode`, `modifiers: KeyModifiers`, `kind: KeyEventKind`
- `enum MouseButton`: `Left`, `Middle`, `Right`, `Back`, `Forward`
- `enum MouseEventKind`: `Down(MouseButton)`, `Up(MouseButton)`, `Drag(MouseButton)`, `Move`, `ScrollUp`, `ScrollDown`, `ScrollLeft`, `ScrollRight`
- `struct MouseEvent`: `kind`, `position: geometry.Position`, `modifiers: KeyModifiers`, `click_count: i64 = 1`
- `enum Event`: `Key(KeyEvent)`, `Mouse(MouseEvent)`, `Resize(geometry.Size)`, `FocusGained`, `FocusLost`, `Paste(str)`

#### 함수

- `read(term: mut Terminal) -> Result<Event, TerminalError>` — 다음 이벤트가 도착할 때까지 블로킹 대기
- `try_read(term: mut Terminal) -> Result<Event?, TerminalError>` — 논블로킹 즉시 확인(`timeout_ms = 0`)
- `poll(term: mut Terminal, timeout_ms: i64) -> Result<Event?, TerminalError>` (`requires timeout_ms >= 0`) — 지정 시간 내 이벤트 대기, 타임아웃 시 `Ok(none)`
- 좌/우 수식 키 및 단축키 판별:
  - `has_left_ctrl(m)`, `has_right_ctrl(m)`, `has_left_shift(m)`, `has_right_shift(m)`, `has_left_alt(m)`, `has_right_alt(m)`, `has_left_meta(m)`, `has_right_meta(m)`
  - `is_ctrl_c(ev: Event) -> bool`
- 비동기 선언 (`extern`): `poll_async`, `read_async` (현재 Avocet `E4017` 제약으로 `extern` 유지 — `task.scope`에서는 `try_read` + `task.sleep_ms` + `task.is_cancelled` 조합 권장)

#### 좌/우 수식 키 동작 안내

- **Windows**: `ReadConsoleInputW`에서 `Ctrl`/`Alt` 좌우 및 `Shift` 스캔코드 추적이 기본 동작합니다.
- **Linux**: `terminal.enable_enhanced_keyboard(term)` 호출 시 Kitty Keyboard Protocol 지원 터미널(Kitty, WezTerm, Ghostty, Alacritty, Foot 등)에서 좌/우 수식 키를 구분하며, 미지원 터미널에서는 `ctrl = true`, `ctrl_side = ModifierSide.Unknown`으로 안전하게 폴백합니다.

#### 플랫폼·터미널별 주요 키 이벤트 지원 매트릭스

| 키 조합 | Windows (`ReadConsoleInputW`) | POSIX 레거시 ANSI | POSIX Kitty (`enhanced_keyboard`) |
| :--- | :--- | :--- | :--- |
| `Enter` | `KeyCode.Enter` | `KeyCode.Enter` (`\r`, `\n`) | `KeyCode.Enter` (`CSI 13 u`) |
| `Shift+Enter` / `Ctrl+Enter` | `KeyCode.Enter` + 수식 키 | 수식 키 미구분 (대부분 `Enter`) | `KeyCode.Enter` + 수식 키 |
| `Ctrl+J` (`0x0A`) | `KeyCode.Char("j")` + `ctrl` | `KeyCode.Enter` (수식 키 없음 — 하위 호환 유지) | `KeyCode.Char("j")` + `ctrl` |
| `Backspace` | `KeyCode.Backspace` | `KeyCode.Backspace` (`0x7F`, `0x08`) | `KeyCode.Backspace` (`CSI 127 u`) |
| `Ctrl+Backspace` | `KeyCode.Backspace` + `ctrl` | 터미널 의존 (`0x08` 전송 시 일반 `Backspace`와 미구분) | `KeyCode.Backspace` + `ctrl` |
| `Ctrl+Left` / `Ctrl+Right` | `Left` / `Right` + `ctrl` | `Left` / `Right` + `ctrl` (`CSI 1;5D/C`) | `Left` / `Right` + `ctrl` |
| `Ctrl+Shift+Left/Right` | `Left` / `Right` + `ctrl+shift` | `Left` / `Right` + `ctrl+shift` (`CSI 1;6D/C`) | `Left` / `Right` + `ctrl+shift` |
| `Shift+Home` / `Shift+End` | `Home` / `End` + `shift` | `Home` / `End` + `shift` (`CSI 1;2H/F`) | `Home` / `End` + `shift` |
| `Ctrl+Home` / `Ctrl+End` | `Home` / `End` + `ctrl` | `Home` / `End` + `ctrl` (`CSI 1;5H/F`) | `Home` / `End` + `ctrl` |
| `Shift+Tab` | `KeyCode.BackTab` + `shift` | `KeyCode.BackTab` + `shift` (`CSI Z`) | `KeyCode.BackTab` + `shift` |
| `Ctrl+A` / `C` / `X` / `V` / `Z` / `Y` | `Char("a".."z")` + `ctrl` | `Char("a".."z")` + `ctrl` (`0x01..0x1A`) | `Char("a".."z")` + `ctrl` |

---

### 3.8. `terminal.clipboard`

#### 타입

- `enum ClipboardTarget`: `Clipboard`, `Primary`
- `enum ClipboardBackend`: `Win32`, `Wayland`, `X11`, `Osc52`, `Unavailable`
- `struct ClipboardCapabilities`: `backend`, `can_read`, `can_write`, `supports_primary`

#### 함수

- `capabilities() -> ClipboardCapabilities`
- `get_text(target: ClipboardTarget = ClipboardTarget.Clipboard) -> Result<str, TerminalError>`
- `set_text(text: str, target: ClipboardTarget = ClipboardTarget.Clipboard) -> Result<(), TerminalError>`
- `clear(target: ClipboardTarget = ClipboardTarget.Clipboard) -> Result<(), TerminalError>`
- `set_text_osc52(term: mut Terminal, text: str, target: ClipboardTarget = ClipboardTarget.Clipboard) -> Result<(), TerminalError>` — SSH·원격 터미널에서도 동작하는 OSC 52 복사
- `get_text_osc52(term: mut Terminal, timeout_ms: i64 = 500, target: ClipboardTarget = ClipboardTarget.Clipboard) -> Result<str, TerminalError>` (`requires timeout_ms >= 0`)

---

### 3.9. `terminal.tui.layout`

#### 타입

- `enum Direction`: `Horizontal`, `Vertical`
- `enum Constraint`: `Fixed(i64)`, `Percentage(i64)`, `Min(i64)`, `Max(i64)`, `Ratio(i64, i64)`, `Fill(i64)`
- `struct Layout`: `direction = Direction.Vertical`, `constraints: [Constraint] = []`, `margin: geometry.Margin = Margin {}`, `spacing: i64 = 0` (`invariant spacing >= 0`)

#### 함수

- `split(layout: Layout, area: geometry.Rect) -> [geometry.Rect]`
- `split_horizontal(constraints: [Constraint], area: geometry.Rect, spacing: i64 = 0) -> [geometry.Rect]`
- `split_vertical(constraints: [Constraint], area: geometry.Rect, spacing: i64 = 0) -> [geometry.Rect]`
- `inner(area: geometry.Rect, padding: geometry.Padding) -> geometry.Rect`
- `center(area: geometry.Rect, width: Constraint, height: Constraint) -> geometry.Rect`

#### 분배 규칙

1. `Fixed`, `Percentage`, `Ratio`, `Min`, `Max` 초기 할당 후 남은 공간이 있으면 `Fill(weight)`(우선) 또는 `Min`에 비례 분배합니다.
2. 전체 합이 가용 크기를 초과하면 `Max`/`Percentage`/`Ratio`를 먼저 축소하고, 그래도 부족하면 `Min`/`Fixed`를 축소해 모든 반환 `Rect`가 부모 영역 내에 안전하게 수렴합니다.

---

### 3.10. `terminal.tui.buffer`

#### 타입

- `struct Cell`: `symbol: str = " "`, `style: style.Style = Style {}`, `skip: bool = false` (전각 문자의 두 번째 셀 표시)
- `struct Buffer`: `area: geometry.Rect`, `cells: [Cell]`
- `struct CellDiff`: `col: i64`, `row: i64`, `cell: Cell`

#### 유니코드 폭 및 텍스트 유틸리티

- `display_width(text: str) -> i64` — ASCII(1), 한글/CJK/이모지(2), 결합·제어 문자(0) 폭 합산
- `truncate_to_width(text: str, max_width: i64) -> str` (`requires max_width >= 0`)
- `wrap_text(text: str, max_width: i64) -> [str]` (`requires max_width >= 0`) — 개행 보존, 단어 경계 및 폭 기반 자동 줄바꿈

#### 버퍼 조작 및 차분 렌더링

- `new_buffer(area: geometry.Rect) -> Buffer`
- `resize(buf: mut Buffer, area: geometry.Rect)` — 교집합 셀을 보존하며 크기 변경
- `clear(buf: mut Buffer)` / `clear_area(buf: mut Buffer, area: geometry.Rect)`
- `get_cell(buf: Buffer, col: i64, row: i64) -> Cell?` / `set_cell(buf: mut Buffer, col: i64, row: i64, cell: Cell) -> bool`
- `set_style(buf: mut Buffer, area: geometry.Rect, s: style.Style)` — 문자는 유지하고 스타일만 `merge`
- `write_text(buf, col, row, text, max_width) -> i64` / `write_styled(buf, col, row, text, s, max_width) -> i64` — 실제 출력된 표시 폭 반환(전각 문자 후속 셀·고아 셀 자동 정리 및 결합 문자 병합 포함)
- `fill_rect(buf: mut Buffer, area: geometry.Rect, symbol: str, s: style.Style)`
- `diff(previous: Buffer, current: Buffer) -> [CellDiff]` — 변경된 비-`skip` 셀만 추출
- `render_diff(term: mut Terminal, diffs: [CellDiff]) -> Result<(), TerminalError>` — 연속 셀의 중복 커서 이동·중복 SGR을 생략하고 DEC Mode 2026 동기화 업데이트로 플러시
- `render_full(term: mut Terminal, buf: Buffer) -> Result<(), TerminalError>`

---

### 3.11. `terminal.tui.widget`

#### 주요 타입

- `enum BorderStyle`: `Plain`, `Rounded`, `Double`, `Thick`, `Ascii`, `Borderless`
- `enum WrapMode`: `NoWrap`, `Word`, `Char`
- 포커스/히트: `FocusId { id: str }`, `FocusOrder { ids: [FocusId], active: FocusId? }`, `HitRegion { id: FocusId, area: Rect }`, `RenderResult { hits: [HitRegion], cursor: Position? }`
- 위젯 설정·상태 구조체:
  - `Block { title, title_alignment, border, border_style, padding, style }`
  - `Paragraph { text, style, alignment, wrap, scroll_offset }`
  - `ListItem { text, style }`, `ListState { selected, scroll_offset }`
  - `TableColumn { header, constraint, alignment }`, `TableRow { cells, style }`, `TableState { selected_row, scroll_offset }`
  - `TextInputState { value, cursor, placeholder, focused, selection_start }`
  - `Gauge { ratio, label, bar_style, track_style }` (`invariant ratio >= 0.0 and ratio <= 1.0`)
  - `Tabs { titles, selected, style, highlight_style }`
  - `Modal { title, width, height, backdrop_style }`
- `enum Node<Msg>`: 선언적 UI 트리 노드(`Empty`, `Spacer`, `Text`, `Paragraph`, `Focusable`, `Block`, `Padding`, `Column`, `Row`, `List`, `Table`, `TextInput`, `Button`, `Checkbox`, `Gauge`, `Tabs`, `Modal`)

#### 선언적 빌더 함수

- 기본/레이아웃: `empty()`, `spacer(weight = 1)`, `text(content)`, `styled_text(content, s)`, `paragraph(spec)`, `focusable(id, child)`, `block(title, child)`, `block_with(spec, children)`, `padding(pad, child)`, `column(children)`, `column_with(spec, children)`, `row(children)`, `row_with(spec, children)`
- 데이터/입력 위젯:
  - `list(items, state, highlight_style = Style {})`
  - `table(columns, rows, state, highlight_style = Style {})`
  - `text_input(state, s = Style {})`
  - `button(label, on_press: Msg, focused = false, s = Style {})`
  - `checkbox(label, checked, on_toggle: Msg, s = Style {})`
  - `gauge(spec)`
  - `tabs(spec, tab_msgs: [Msg] = [])`
  - `modal(spec, child)`

> **팁 (제네릭 타입 추론)**: `let g = ui.gauge<Msg>(...)`나 `let p = ui.paragraph<Msg>(...)`처럼 `Msg` 타입을 인자나 기대 타입에서 추론할 수 없는 독립 `let` 바인딩에서는 `<Msg>`를 명시하세요. `ui.column([ui.text("a"), ui.button("b", Msg.Ok)])`처럼 리스트 안에 `Msg`가 포함된 요소가 있으면 자동으로 추론됩니다.

#### 포커스 · 상태 · 렌더링 · 클릭 라우팅

- 포커스/히트: `focus_next(order)`, `focus_prev(order)`, `focus_set(order, id)`, `hit_test(hits, pos) -> FocusId?` (Z-order 최상위 우선)
- 목록/테이블 선택 이동: `list_select_next(state, count)`, `list_select_prev(state, count)`, `table_select_next(state, count)`, `table_select_prev(state, count)`
- 유니코드 안전 입력창 편집: `text_input_insert(state, text)`, `text_input_backspace(state)`, `text_input_delete(state)`, `text_input_move_left(state)`, `text_input_move_right(state)`, `text_input_selected_text(state) -> str?`
- 렌더링 및 클릭 디스패치:
  - `render_node<Msg>(buf: mut Buffer, area: Rect, node: Node<Msg>) -> RenderResult`
  - `hit_message<Msg>(area: Rect, node: Node<Msg>, pos: Position) -> Msg?` — `Button`, `Checkbox`, `Tabs`의 좌클릭 좌표를 해당 `Msg`로 변환

---

### 3.12. `terminal.tui.app`

#### 타입

- `enum Transition<State>`: `Continue(State)`, `Exit(State)`
- `struct AppConfig`: `alternate_screen = true`, `mouse_capture = true`, `bracketed_paste = true`, `focus_events = false`, `enhanced_keyboard = false`, `tick_rate_ms = 16` (`invariant tick_rate_ms > 0`)
- `struct Frame`: `area: Rect`, `buffer: Buffer`, `cursor: Position? = none`
- `struct Session`: 더블 버퍼·터미널 핸들·하드웨어 커서 상태를 캡슐화하는 런타임 세션

#### 세션 런타임 함수 (권장, 네이티브 완전 지원)

- `begin(config: AppConfig = AppConfig {}) -> Result<Session, TerminalError>`
- `end(session: mut Session)` — `defer app.end(sess)`로 터미널 완전 복원
- `area(session: Session) -> geometry.Rect` / `last_diff_count(session: Session) -> i64`
- `new_frame(session: Session) -> Frame` — 즉시 모드 렌더링용 빈 프레임 생성
- `render_tree<Msg>(session: mut Session, tree: widget.Node<Msg>) -> Result<widget.RenderResult, TerminalError>` — MVU 트리 렌더 + 차분 출력 + 하드웨어 커서 자동 배치
- `render_frame(session: mut Session, frame: Frame) -> Result<(), TerminalError>` — 즉시 모드 프레임 차분 출력 + 하드웨어 커서 배치
- `next_event(session: mut Session) -> Result<event.Event?, TerminalError>` — `tick_rate_ms` 폴링 및 `Event.Resize` 발생 시 내부 버퍼 자동 리사이즈
- `dispatch_click<Msg>(session: Session, tree: widget.Node<Msg>, ev: event.Event) -> Msg?` — 좌클릭 이벤트를 선언적 위젯의 `Msg`로 변환

#### 즉시 모드(Immediate Mode) 예시

```avocet
let mut sess = app.begin(app.AppConfig { tick_rate_ms: 33 })?
defer app.end(sess)

let mut running = true
while running {
    let mut f = app.new_frame(sess)
    let mut b = f.buffer
    let _ = buffer.write_text(b, 2, 1, "Immediate Mode — Press q", f.area.width - 2)
    f.buffer = b
    app.render_frame(sess, f)?

    match app.next_event(sess)? {
        Some(ev) => {
            if event.is_ctrl_c(ev) {
                running = false
            }
        }
        none => {}
    }
}
```

> **참고 (`extern` 러너)**: 고차 함수 시그니처 `run`, `run_immediate`, `run_async`, `run_immediate_async`는 현재 Avocet 네이티브 백엔드 제약(`E4017`)으로 `pub extern` 선언 상태입니다. 자세한 내용은 [README.md §11](../README.md#11-현재-제약-사항-및-미구현미검증-항목-known-limitations--unverified-scope)을 참고하세요.

---

## 4. Avocet 환경 사용 시 주의사항

1. **항상 `defer`로 복원 등록**: `terminal.enter_raw()` 직후 `defer terminal.restore(term)`, `app.begin(...)` 직후 `defer app.end(sess)`를 등록해야 에러(`?`)로 빠져나가도 셸이 Raw 모드나 대체 화면에 갇히지 않습니다.
2. **열거형 비교는 `match` 사용**: Avocet에서는 사용자 정의 열거형(`KeyCode`, `ModifierSide`, `Color` 등)에 `==` 연산자를 사용할 수 없으므로 `match`로 분기하세요.
3. **`mut` 파라미터 전달**: Avocet 네이티브 코드젠은 구조체 필드(`state.buf`)를 직접 `mut` 인자로 넘기는 것을 허용하지 않습니다. `let mut b = state.buf`로 로컬 바인딩에 꺼낸 뒤 호출하고 `state.buf = b`로 되돌려 저장하세요.
4. **예제 프로젝트 참고**:
   - 저수준~중수준 기능 전체 시연: [examples/showcase](../examples/showcase/README.md)
   - 고수준 선언적 MVU TUI 앱: [examples/tui_app](../examples/tui_app/README.md)
