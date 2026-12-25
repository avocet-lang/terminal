# editor_demo

`terminal` `0.1.1`에 추가된 위젯 및 상호작용 기능을 한 화면에서 테스트할 수 있는 예제 애플리케이션입니다.

## 시연 기능

- **`TextArea` 멀티라인 입력**: 줄 번호 거터(`F3`), `WrapMode` 전환(`F2`: Word / Char / NoWrap), `\r\n → \n` 정규화, 다중 행 선택, 하드웨어 커서 배치, 세로·가로 스크롤
- **`TextInput` 보강 편집**: `Ctrl+Left/Right` 단어 이동, `Ctrl+Backspace/Delete` 단어 삭제, `Shift+화살표` / `Ctrl+Shift+화살표` / `Ctrl+A` 블록 선택
- **마우스 상호작용**:
  - `app.dispatch_focus` 클릭-투-포커스 전환
  - `TextInput` / `TextArea` 클릭 커서 배치, 드래그 선택, 더블클릭 단어 선택, 트리플클릭 줄/전체 선택, 마우스 휠 스크롤
  - `Tree` 항목 클릭 선택 및 펼침/접힘 토글 (`▾` / `▸`)
  - `Paragraph` 세로 스크롤바 표시 및 마우스 휠 스크롤
- **다중 스타일 텍스트**: 상단 상태 바 `Span` / `RichLine` (`rich_text`)
- **클립보드 연동**: `Ctrl+C` 복사, `Ctrl+X` 잘라내기, `Ctrl+V` 붙여넣기
- **`Modal` 포커스 차단 및 배경 클릭 닫기**: `F4`로 도움말 모달 열기/닫기, 배경 영역 클릭 닫기 (`hit_modal_backdrop`)

## 실행 방법

```bash
cd examples/editor_demo
avocet run
```

## 단축키

| 키 / 조작 | 동작 |
| :--- | :--- |
| `Tab` / `Shift+Tab` | 포커스 패널 이동 |
| 마우스 클릭 | 클릭한 패널로 포커스 전환 및 커서/선택 이동 |
| 마우스 드래그 | 텍스트 블록 선택 |
| 더블클릭 / 트리플클릭 | 단어 선택 / 줄(또는 전체) 선택 |
| 마우스 휠 | `TextArea` / `Tree` / `Preview` 스크롤 |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | 복사 / 잘라내기 / 붙여넣기 |
| `Ctrl+A` | 전체 선택 |
| `F2` | `WrapMode` 전환 (`Word` → `Char` → `NoWrap`) |
| `F3` | `TextArea` 줄 번호 표시 토글 |
| `F4` | 도움말 모달 열기 / 닫기 |
| `Esc` | 모달 닫기 / 종료 (`Ctrl+Q`도 지원) |
