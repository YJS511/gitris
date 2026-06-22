# Gitris Win32 API 사용 정리

이 문서는 Gitris 프로젝트에서 강의자료에 나온 Win32 API를 어떻게 활용했는지 정리한 내용이다.

Gitris는 선택한 폴더를 감시하고, 파일·폴더의 생성/수정/삭제/이름 변경 이벤트를 보드 형태로 시각화하는 Win32 데스크톱 프로그램이다.

## 1. 사용한 강의자료

프로젝트 구현에 참고한 강의자료는 다음과 같다.

| 강의자료 | 프로젝트와 연결되는 내용 |
| --- | --- |
| `05_파일처리.pdf` | 파일 열기, 읽기, 쓰기, 핸들 닫기 |
| `06_파일정보획득.pdf` | 파일 크기, 수정 시간, 파일 속성 획득 |
| `파일_디렉터리_탐색.pdf` | 디렉터리 내부 파일 탐색 |
| `ReadDirectoryChagesW.pdf` | 폴더 변경 감지 |

## 2. 핵심 Win32 API 5개

발표에서 핵심 API 5개로 설명하기 좋은 항목은 다음과 같다.

| API | 사용 파일 | 역할 |
| --- | --- | --- |
| `CreateFileW` | `gitris/core/Watcher.cpp`, `gitris/core/Snapshot.cpp`, `gitris/core/Storage.cpp` | 감시 폴더 핸들 열기, 파일 열기 |
| `ReadFile` | `gitris/core/Snapshot.cpp`, `gitris/core/Storage.cpp` | 파일 내용을 읽어서 줄 수 계산과 변경 전후 비교 |
| `WriteFile` | `gitris/core/Storage.cpp` | 이벤트 로그(`events.log` / `events.jsonl`) 저장 |
| `CloseHandle` | `gitris/core/Watcher.cpp`, `gitris/core/Snapshot.cpp`, `gitris/core/Storage.cpp` | 사용이 끝난 파일/폴더/스레드 핸들 정리 |
| `ReadDirectoryChangesW` | `gitris/core/Watcher.cpp` | 감시 폴더의 파일 변경 이벤트 감지 |

## 3. 추가로 사용한 강의 API

핵심 5개 외에도 강의자료에 나온 API를 추가로 사용했다.

| API | 사용 파일 | 역할 |
| --- | --- | --- |
| `FindFirstFileW` | `gitris/core/Snapshot.cpp` | 감시 시작 시 폴더 안 첫 번째 파일 탐색 |
| `FindNextFileW` | `gitris/core/Snapshot.cpp` | 폴더 안 다음 파일 계속 탐색 |
| `FindClose` | `gitris/core/Snapshot.cpp` | 파일 탐색 핸들 정리 |
| `GetFileAttributesExW` | `gitris/core/Snapshot.cpp` | 파일 속성, 파일 크기, 수정 시간 획득 |
| `GetFileSizeEx` | `gitris/core/Snapshot.cpp` | 실제 파일 크기 확인 |

## 4. 프로그램 작동 흐름

Gitris의 전체 작동 흐름은 다음과 같다.

```text
프로그램 실행
  ↓
감시 폴더 선택
  ↓
CreateFileW로 감시 폴더 핸들 열기
  ↓
ReadDirectoryChangesW로 파일 변경 감지
  ↓
변경 이벤트 종류 판단
  ↓
ReadFile / GetFileSizeEx로 파일 상태 읽기
  ↓
WriteFile로 .gitris 이벤트 로그 저장
  ↓
보드에 블럭 추가
  ↓
테마 이미지로 화면 표시
```

## 5. API별 구현 설명

### CreateFileW

`CreateFileW`는 파일이나 폴더를 열 때 사용했다.

`Watcher.cpp`에서는 감시 대상 폴더의 핸들을 열기 위해 사용한다. 이 핸들을 `ReadDirectoryChangesW`에 넘겨서 폴더 변경을 감지한다.

`Snapshot.cpp`와 `Storage.cpp`에서는 파일 내용을 읽거나 로그 파일을 쓰기 위해 사용한다.

### ReadDirectoryChangesW

`ReadDirectoryChangesW`는 이 프로젝트의 핵심 API다.

선택한 폴더와 하위 폴더 안에서 파일·폴더의 생성, 수정, 삭제, 이름 변경이 발생하면 Windows가 이벤트를 알려준다. Gitris는 이 이벤트를 받아서 보드에 블럭으로 표시한다.

감시 필터에는 `FILE_NOTIFY_CHANGE_FILE_NAME`(파일), `FILE_NOTIFY_CHANGE_DIR_NAME`(폴더), `FILE_NOTIFY_CHANGE_LAST_WRITE`·`FILE_NOTIFY_CHANGE_SIZE`(내용 변경)를 함께 지정해서 파일뿐 아니라 폴더 변경도 감지한다. 폴더 이벤트는 내용이 없으므로 `+0 -0`으로 기록되며, 보드에서는 파일과 동일하게 표시된다.

Windows는 파일 하나를 생성할 때도 `ADD`, `MOD`, `MOD`처럼 여러 이벤트를 보낼 수 있다. 특히 Excel 같은 Office 프로그램은 실제 `.xlsx` 파일을 만들기 전에 임시 파일, 잠금 파일, 이름 변경 이벤트를 함께 발생시킨다. 그래서 `Watcher.cpp`에서 짧은 시간 안에 발생한 이벤트를 하나로 정리하고, `PathUtils.cpp`에서 Office 임시 파일을 무시하도록 개선했다.

```text
ADD + MOD + MOD → ADD 1개
MOD + MOD       → MOD 1개
임시 파일 REN 최종 파일 → 최종 파일 ADD 1개
```

### ReadFile

`ReadFile`은 변경된 파일 내용을 읽는 데 사용한다.

읽은 내용은 줄 수 계산과 변경 전후 비교(추가/삭제 줄 수 계산)에 사용된다. 비교용 내용은 메모리에만 보관하며 디스크에는 저장하지 않는다. 파일 크기가 너무 크면 전체 내용을 읽지 않고 기본 정보(크기·수정 시간)만 사용한다.

### WriteFile

`WriteFile`은 `.gitris` 폴더에 이벤트 기록을 남길 때 사용한다.

저장되는 파일은 다음과 같다.

```text
.gitris/
├── events.log
└── events.jsonl
```

### CloseHandle

`CloseHandle`은 열린 핸들을 정리할 때 사용한다.

Win32 API에서는 파일, 폴더, 스레드 같은 리소스를 사용한 뒤 직접 닫아야 한다. 닫지 않으면 리소스 누수가 생길 수 있기 때문에 파일 처리 후 반드시 호출한다.

## 6. 화면 처리와의 연결

파일 변경이 감지되면 Core 영역에서 이벤트를 만들고, View 영역으로 전달한다.

```text
Watcher.cpp
  ↓
Snapshot.cpp
  ↓
Storage.cpp
  ↓
GitrisView::AddFileEventBlock()
  ↓
Board.cpp
  ↓
Renderer.cpp
```

이후 `Board.cpp`에서 이벤트 종류를 타일 종류로 바꾸고, `Renderer.cpp`에서 현재 선택된 테마 이미지로 화면에 그린다.

## 7. 정리

Gitris는 강의에서 배운 파일 처리, 파일 정보 획득, 디렉터리 탐색, 폴더 변경 감지 API를 활용한 프로젝트다.

핵심적으로 사용한 API는 다음 5개다.

```text
CreateFileW
ReadFile
WriteFile
CloseHandle
ReadDirectoryChangesW
```

추가로 `FindFirstFileW`, `FindNextFileW`, `FindClose`, `GetFileAttributesExW`, `GetFileSizeEx`도 사용해서 감시 대상 폴더의 초기 파일 상태와 변경된 파일 정보를 관리한다.

---

## 8. 파일별 역할

프로젝트는 크게 진입점, Core 영역, View 영역으로 나뉜다.

### 진입점

| 파일 | 역할 |
| --- | --- |
| `main.cpp` | 프로그램 시작점. Win32 윈도우 클래스 등록, 메시지 루프 실행. 마우스·키보드·페인트 등 모든 윈도우 메시지를 받아서 GitrisCore / GitrisView로 분배한다. `WS_THICKFRAME` + `WM_NCCALCSIZE`/`WM_NCHITTEST`/`WM_SIZING`으로 테두리 없는 창을 마우스로 리사이즈하고, 그에 맞춰 보드를 격자 단위로 늘린다. |
| `GitrisCore.h / GitrisCore.cpp` | Core 영역의 공개 API 모음. `core/` 하위 파일들이 구현한 기능을 외부(View, main)에 노출하는 얇은 중계 계층이다. |
| `GitrisView.h / GitrisView.cpp` | View 영역의 공개 API 모음. `view/` 하위 파일들이 구현한 그리기·패널 기능을 외부(main)에 노출하는 얇은 중계 계층이다. |

### Core 영역 (`core/`)

| 파일 | 역할 |
| --- | --- |
| `PathUtils.h / PathUtils.cpp` | 경로 조작, UTF-8↔Wide 인코딩 변환, 타임스탬프 생성. 임시파일·빌드 폴더를 항상 걸러내는 `ShouldIgnorePath()`가 핵심이다. |
| `Snapshot.h / Snapshot.cpp` | 파일·폴더 하나의 내용·크기·수정 시간을 캡처하는 메모리 스냅샷 구조체와 읽기 함수. 변경 전후 비교(추가/삭제 줄 수)에만 쓰이며 디스크에는 저장하지 않는다. 감시 시작 시 `FindFirstFileW`/`FindNextFileW`로 폴더를 순회해서 초기 상태를 만든다. |
| `Storage.h / Storage.cpp` | `.gitris` 저장 폴더 생성·관리, `events.log` / `events.jsonl` 기록. 프로그램 재시작 시 저장된 이벤트를 읽어 보드를 복원하는 기능도 담당한다. |
| `Watcher.cpp` | `ReadDirectoryChangesW`를 사용하는 백그라운드 스레드. 이벤트를 받아 중복·연속 이벤트를 압축하고, 메모리 스냅샷 비교 후 최종 이벤트를 View로 전달한다. 폴더 자체의 수정(자식 변경) 이벤트는 노이즈라 걸러낸다. |
| `ProjectManager.cpp` | 여러 감시 폴더 목록을 `gitris_projects.txt`에 저장·불러오기. 폴더 전환 시 기존 Watcher를 중단하고 새 폴더로 재시작한다. |

### View 영역 (`view/`)

| 파일 | 역할 |
| --- | --- |
| `Board.h / Board.cpp` | 블럭 목록과 보드 크기(열·행)를 관리. 블럭 추가·삭제·리플로우(크기 변경 시 재배치), 마우스 위치에서 블럭 검색, 스레드 간 잠금 처리. |
| `Renderer.h / Renderer.cpp` | GDI로 화면을 그린다. 헤더 바(타이틀·버튼), 체커보드 배경, BMP 타일 이미지를 순서대로 그리며, 테마 선택에 따라 사용할 이미지 폴더를 결정한다. |
| `SettingsPanel.h / SettingsPanel.cpp` | 설정 창(폴더·테마·로그·정보 탭)을 구현. 프로젝트 추가·삭제·전환, 테마별 미리보기 이미지 행(오너 드로우, `WM_DRAWITEM`)으로 테마 변경, 이벤트 로그 열람, 항상 위 표시 및 팀 정보 표시 등 주요 설정을 처리한다. |
| `BlockDetailPanel.h / BlockDetailPanel.cpp` | 블럭 클릭 시 나타나는 이벤트 상세 창. 이벤트 종류 색상 헤더와 시간·경로·종류·변경 줄을 표시한다. 창은 `AdjustWindowRectEx`로 내용 영역이 정확히 맞게 만들고, 닫기는 우상단 X 버튼으로 처리한다. |

---

## 9. 파일 간 상호작용

### 9-1. 파일 변경 감지 → 보드 표시

파일이 변경되면 아래 순서로 정보가 흐른다.

```text
[OS]
  ReadDirectoryChangesW 이벤트 발생
  ↓
[core/Watcher.cpp]
  ProcessNotifyBuffer()로 이벤트 묶음 수신
  ShouldIgnorePath()로 임시파일 등 제외  ← PathUtils.cpp
  SuppressBurstModify()로 연속 이벤트 압축
  ↓
[core/Snapshot.cpp]
  ReadFileSnapshot()으로 변경 후 파일 내용 캡처(메모리)
  변경 전후 비교로 추가/삭제 줄 수 계산
  ↓
[core/Storage.cpp]
  AppendEvent()로 events.log / events.jsonl 기록
  ↓
[GitrisView::AddFileEventBlock()]  ← GitrisView.cpp
  ↓
[view/Board.cpp]
  BoardAddBlock()으로 블럭 목록에 추가
  ↓
[main.cpp]
  PostMessageW(kGitrisEventMessage) 수신 → InvalidateRect
  ↓
[view/Renderer.cpp]
  DrawScene()으로 헤더·배경·타일 이미지 화면에 그리기
```

### 9-2. 블럭 클릭 → 상세 창

```text
[main.cpp] WM_LBUTTONDBLCLK or WM_LBUTTONDOWN
  ↓
[GitrisView::ShowBlockDetail()]  ← GitrisView.cpp
  ↓
[view/Board.cpp]
  TryGetBlockAt()으로 클릭 위치의 블럭 찾기
  ↓
[view/BlockDetailPanel.cpp]
  ShowBlockDetailPanel()으로 이벤트 상세 창 표시
  (시간·경로·종류·변경 줄 수 표시)
```

### 9-3. 설정 창 → 프로젝트 전환

```text
[view/SettingsPanel.cpp] 폴더 탭 → [적용] 버튼
  ↓
[GitrisCore::SwitchProject()]  ← GitrisCore.h
  ↓
[core/Watcher.cpp] StopWatcher() → 기존 감시 중단
  ↓
[view/Board.cpp] BoardClear() → 보드 초기화
  ↓
[core/ProjectManager.cpp] 활성 프로젝트 변경
  ↓
[core/Watcher.cpp] StartWatcher() → 새 폴더 감시 시작
  ↓
[core/Storage.cpp] LoadStoredEvents() → 저장된 이벤트 불러오기
  ↓
[view/Board.cpp] 블럭 복원 → 화면 갱신
```

### 9-4. 경로 필터링 (항상 ON)

임시파일·빌드 산출물 필터링은 사용자 설정 없이 항상 적용된다.

```text
[core/Watcher.cpp] ReadDirectoryChangesW 이벤트 수신
  ↓
[core/PathUtils.cpp] ShouldIgnorePath()
  .gitris / .git / .vs / debug / release / x64 / arm64 경로 제외
  ~* / *.tmp / *.temp / 8자리 16진수 임시파일 제외
  ↓
  제외 대상 → 무시
  아닌 경우 → Snapshot / Storage / View 전달
```

### 9-5. 창 크기 조절 → 보드 확장

창 가장자리를 마우스로 드래그하면 보드가 격자 단위로 늘어나거나 줄어든다.

```text
[main.cpp] WS_THICKFRAME 창 + WM_NCCALCSIZE(프레임 제거)
  ↓
[main.cpp] WM_NCHITTEST
  가장자리 → 리사이즈 핸들(HTLEFT/HTBOTTOM/HTBOTTOMRIGHT 등)
  그 외   → HTCLIENT (헤더·빈 영역 드래그는 창 이동)
  ↓
[main.cpp] WM_SIZING
  GitrisView::SnapWindowSize()로 드래그 크기를 32px 격자에 맞춤
  ↓
[main.cpp] WM_SIZE
  GitrisView::FitBoardToClient()로 새 크기에 맞는 열·행 재계산
  ↓
[view/Board.cpp] BoardResize() → 블럭 리플로우 → 화면 갱신
```

크기 범위는 `WM_GETMINMAXINFO`(`GitrisView::GetBoardSizeLimits`)로 2~8열 × 6~20행으로 제한하며, `Ctrl` + `0` 또는 우클릭 메뉴의 `보드 크기 초기화`로 기본 4×12로 되돌린다.
