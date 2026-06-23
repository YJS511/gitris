# 🧱 Gitris

<p align="center">
  <img src="./gitris/assets/readme/gitris-icon.png" width="96" alt="Gitris app icon">
  <br>
  <strong>파일 변경 기록을 작은 블럭 보드로 쌓아 보는 Win32 데스크톱 도구</strong>
  <br>
</p>

Win32 API 기반 파일 변경 기록 시각화 프로그램입니다. Gitris는 선택한 폴더를 감시하고, 변경 이력을 `.gitris` 저장소에 기록하며, 변경 흐름을 32px 타일 보드에 시간 순서대로 표시합니다.

---

## ✨ 주요 기능

| 기능 | 설명 |
| --- | --- |
| 👀 실시간 감시 | 선택한 폴더와 하위 폴더의 파일·폴더 생성, 수정, 삭제, 이름 변경 감지 |
| 🧾 변경 기록 | `.gitris/events.log`, `.gitris/events.jsonl`에 이벤트 저장 |
| 🧱 블럭 보드 | 파일 변경 이벤트를 32px 타일로 표시 |
| 🎨 테마 선택 | 블럭, 몬스터볼, 고대 생물, RPG 아이템 테마 지원 |
| 📋 전체 로그 | 설정 창의 `전체 로그` 탭에서 이벤트 기록 확인 |
| 📁 멀티 프로젝트 | 등록한 폴더를 모두 감시·기록하고, 설정 창에서 화면에 표시할 폴더 전환 |

---

## 🎨 테마

설정 창의 `테마` 탭 또는 우클릭 메뉴에서 테마를 바꿀 수 있습니다. 선택한 테마는 실행 파일 옆 `gitris_theme.txt`에 저장되고 다음 실행 시 복원됩니다.

| 위치 | 방법 |
| --- | --- |
| ⚙️ 설정 창 | 헤더의 `⚙` 버튼 클릭 후 왼쪽 `테마` 탭 선택, 각 테마의 미리보기 이미지 행을 눌러 즉시 전환 |
| 🖱️ 우클릭 메뉴 | 보드 우클릭 후 `테마` 메뉴에서 선택 |

<table>
  <tr>
    <td align="center" width="50%">
      <img src="./gitris/assets/readme/theme-icon-blocks.png" width="56" alt="블럭 테마 아이콘"><br>
      <strong>🧱 블럭 테마</strong><br>
      <img src="./gitris/assets/readme/theme-blocks.png" width="360" alt="블럭 테마 미리보기">
    </td>
    <td align="center" width="50%">
      <img src="./gitris/assets/readme/theme-icon-monsterball.png" width="56" alt="몬스터볼 테마 아이콘"><br>
      <strong>🔴 몬스터볼 테마</strong><br>
      <img src="./gitris/assets/readme/theme-monsterball.png" width="360" alt="몬스터볼 테마 미리보기">
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="./gitris/assets/readme/theme-icon-ancient.png" width="56" alt="고대 생물 테마 아이콘"><br>
      <strong>🦖 고대 생물 테마</strong><br>
      <img src="./gitris/assets/readme/theme-ancient.png" width="360" alt="고대 생물 테마 미리보기">
    </td>
    <td align="center" width="50%">
      <img src="./gitris/assets/readme/theme-icon-rpg.png" width="56" alt="RPG 아이템 테마 아이콘"><br>
      <strong>🧪 RPG 아이템 테마</strong><br>
      <img src="./gitris/assets/readme/theme-rpg.png" width="360" alt="RPG 아이템 테마 미리보기">
    </td>
  </tr>
</table>

---

## 🧩 타일 구성

| 이벤트 | 블럭 | 몬스터볼 | 고대 생물 | RPG 아이템 | 파일 |
| --- | --- | --- | --- | --- | --- |
| ➕ 생성 | 생성 타일 | 일반 몬스터볼 | 공룡알 | 포션 | `add.bmp` |
| ✏️ 수정 | 수정 타일 | 슈퍼볼 | 뼈다귀 화석 | 마법서 | `modify.bmp` |
| 🗑️ 삭제 | 삭제 타일 | 하이퍼볼 | 티라노사우르스 머리뼈 | 폭탄 | `delete.bmp` |
| 🏷️ 이름 변경 | 이름 변경 타일 | 마스터볼 | 삼엽충 화석 | 두루마리 | `rename.bmp` |
| 🔀 추가+삭제 혼합 | 혼합 타일 | 이상한 사탕 | 호박 화석 | 맥주잔 | `mixed.bmp` |

혼합 타일은 `plus > 0 && minus > 0`일 때 사용됩니다. 정밀한 line diff가 아니라 줄 수 차이를 기준으로 계산하므로 일반 수정에서는 자주 나오지 않을 수 있습니다.

---

## 🕹️ 조작

| 동작 | 방법 |
| --- | --- |
| 🔎 블럭 상세 보기 | 블럭 클릭 |
| ✋ 창 이동 | 헤더 또는 빈 영역 드래그 |
| ↔️ 블럭 위에서 창 이동 | `Shift` + 드래그 |
| ↕️ 보드 크기 조절 | 창 가장자리·모서리를 마우스로 드래그 (보드가 격자 단위로 따라 늘어남) |
| ♻️ 기본 크기 복원 | `Ctrl` + `0` 또는 우클릭 메뉴 → `보드 크기 초기화` |
| ℹ️ 프로그램 정보 | 헤더 `⚙` 버튼 → 정보 탭, 또는 우클릭 메뉴 → 프로그램 정보 |
| ⚙️ 설정 창 | 헤더 `⚙` 버튼, 왼쪽 탭으로 폴더/테마/전체 로그/정보 전환 |
| 🖱️ 컨텍스트 메뉴 | 보드 우클릭 |
| 🚪 종료 | `Esc` 또는 빈 영역 더블클릭 |

---

## 💾 저장 구조

감시 대상 폴더 안에 `.gitris` 폴더가 자동 생성됩니다.

```text
감시_폴더/
└── .gitris/
    ├── events.log
    └── events.jsonl
```

`events.log` 예시:

```text
[000001] 2026-06-02 14:22:10  MOD  src/main.cpp  +12 -3
[000002] 2026-06-02 14:23:01  ADD  src/widgets  +0 -0
```

`events.jsonl` 예시:

```json
{
  "id":1,
  "time":"2026-06-02 14:22:10",
  "type":"MOD",
  "path":"src/main.cpp",
  "plus":12,"minus":3,
  "dir":0
}
```

폴더 이벤트는 `dir` 값이 `1`이고 `plus`/`minus`는 항상 `0`입니다. 보드와 상세 창에서는 파일과 동일하게 표시됩니다(`dir`은 기록용 메타데이터).

---

## 🗂️ 프로젝트 구조

```text
gitris/
├── README.md
├── .gitignore
└── gitris/
    ├── main.cpp
    ├── GitrisCore.h / GitrisCore.cpp
    ├── GitrisView.h / GitrisView.cpp
    ├── resource.h / resource.rc
    ├── assets/
    │   ├── gitris.ico
    │   ├── readme/
    │   │   ├── gitris-icon.png
    │   │   ├── theme-*.png
    │   │   └── theme-icon-*.png
    │   └── themes/
    │       ├── blocks/
    │       ├── monsterball/
    │       ├── ancient/
    │       └── rpg/
    ├── core/
    └── view/
```

각 테마 폴더는 다음 구조를 가집니다.

```text
theme-name/
├── background.bmp
└── blocks/
    ├── add.bmp
    ├── delete.bmp
    ├── mixed.bmp
    ├── modify.bmp
    └── rename.bmp
```

---

## 🛠️ 빌드

| 항목 | 값 |
| --- | --- |
| 대상 OS | Windows |
| IDE | Visual Studio 2022 |
| 언어 표준 | C++20 |
| 문자 집합 | Unicode |
| 추가 옵션 | `/utf-8` |
| 외부 라이브러리 | 없음 |

---

## 👥 팀 정보

| 소속 | 학번 | 이름 |
| --- | --- | --- |
| 유한대학교 컴퓨터공학과 전공심화 | 202607917 | 용지순 |
| 유한대학교 컴퓨터공학과 전공심화 | 202607909 | 김용빈 |
| 유한대학교 컴퓨터공학과 전공심화 | 202607911 | 김원정 |
