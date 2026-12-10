# PastePlus Paste Handler (PH) 사용 설명서

ClipMaster의 **PastePlus 탭**에 있는 `Paste Handler`(PH) 기능을 설명합니다. PH는 히스토리에 쌓인 clip을 스크립트나 프로그램에 넘겨서
이미지에서 글자 추출하기, 줄바꿈 제거하기, 경로를 탐색기로 열기처럼 **자주 쓰는 작업을 버튼 한 번(또는 단축키 한 번)으로** 실행하게 해 줍니다.

이 파일은 `CPCP.exe`와 같은 폴더에 있고, 설정은 같은 폴더의 `PasteHandler.json`에 저장됩니다.

목차

1. [화면 구성](#1-화면-구성)
2. [기본 사용법](#2-기본-사용법)
3. [어떤 clip이 넘어가는가 (TYPE, IF, CONDITION)](#3-어떤-clip이-넘어가는가-type-if-condition)
4. [HANDLER에 쓸 수 있는 것](#4-handler에-쓸-수-있는-것)
5. [변수 ($clip, $type, $clipN)](#5-변수-clip-type-clipn)
6. [실행 결과와 상태줄](#6-실행-결과와-상태줄)
7. [기본 handler: PH1, PH2](#7-기본-handler-ph1-ph2)
8. [설정 파일 PasteHandler.json](#8-설정-파일-pastehandlerjson)
9. [단축키 (PastePlus 단축키)](#9-단축키-pasteplus-단축키)
10. [예제](#10-예제)
11. [문제 해결](#11-문제-해결)

---

## 1. 화면 구성

PastePlus 탭 맨 위의 `Paste Handler` 구역입니다.

| 영역 | 설명 |
|---|---|
| `usage:` | 이 문서의 경로(`file:///…/PasteHandler.md`)가 **링크**로 표시됩니다. 클릭하면 `.md`에 연결된 프로그램으로 열고, 연결된 프로그램이 없으면 메모장으로 엽니다. 링크 위를 드래그하면 열지 않고 글자만 선택됩니다. |
| `PH1`, `PH2`, `PH3` … 버튼 | 누르면 그 행의 handler를 실행합니다. 행 순서가 PH 번호입니다. |
| `×` 버튼 (행 왼쪽) | 그 행을 삭제합니다. **PH1, PH2는 삭제할 수 없습니다.** |
| `TYPE` | 이 버튼이 대상으로 하는 clip의 종류(`Text`, `Image`, `Audio`, `HTML`, `File`, `Device`, `All`). |
| `IF` | `none` 또는 `regexp`. `regexp`이면 `CONDITION`의 정규식을 통과한 clip만 대상으로 합니다. |
| `CONDITION` | `IF`가 `regexp`일 때 쓰는 정규식. |
| `TOOL DESCRIPTION` | 이 행이 무슨 일을 하는지 적어 두는 설명(실행에는 영향 없음). |
| `HANDLER(bat,cmd,ps1,exe)` | 실행할 스크립트·프로그램·PowerShell 명령과 인자. 이 문서의 핵심 항목입니다. |
| 폴더 아이콘 (행 오른쪽) | HANDLER에 적은 경로가 실제로 있을 때만 나타나며, 누르면 그 파일의 폴더를 탐색기로 엽니다. |
| `+` 버튼 | 행을 하나 추가합니다(최대 16행, 최소 3행). |
| `result` 칸 | handler가 성공하면 그때의 가장 최근 텍스트 clip이 표시됩니다. |
| `status:` | 실행 결과(성공/실패, 종료 코드, 사용한 clip, 실행한 명령, 출력 log). |
| `Current Clip Info` 영역 | 현재 clip의 저장 시각과 형식 개수. |
| 형식 상자 (HTML Format, UNICODE TEXT …) | clip의 형식별 내용. **클릭하면 그 형식으로 붙여넣기**를 합니다. |

`usage:`, `status:`, `Current Clip Info`의 글자와 형식 상자 안의 글자는 모두 **드래그해서 선택하고 `Ctrl+C`로 복사**할 수 있습니다. 형식 상자는 클릭만 하면 붙여넣기를 하고, 글자 위를 드래그해서 선택하면 붙여넣지 않습니다.

## 2. 기본 사용법

1. PastePlus 탭에서 실행하려는 행의 `PH#` 버튼을 누릅니다.
2. 처음 누르면 그 행의 TYPE/IF/CONDITION을 통과한 **가장 최근 clip**이 handler로 넘어갑니다.
3. 같은 버튼을 다시 누르면 **한 단계 더 오래된 clip**이 넘어갑니다. 버튼마다 따로 진행합니다.
4. ClipMaster가 트레이로 숨겨지면 모든 버튼이 다시 가장 최근 clip부터 시작합니다.
5. 조건에 맞는 더 오래된 clip이 없으면 `더 오래된 … clip이 없습니다.`라고 상태줄에 나옵니다.
6. handler는 한 번에 하나만 실행됩니다. 실행 중에 누르면 `handler가 실행 중입니다.`가 나옵니다.

키보드로도 누를 수 있습니다([9장](#9-단축키-pasteplus-단축키) 참고).

## 3. 어떤 clip이 넘어가는가 (TYPE, IF, CONDITION)

### TYPE

| TYPE | 대상 clip |
|---|---|
| `Text` | 텍스트 형식을 가진 clip |
| `Image` | 이미지 형식을 가진 clip |
| `Audio` | 오디오 형식을 가진 clip |
| `HTML` | HTML / RichText 형식을 가진 clip |
| `File` | 파일 목록 형식을 가진 clip |
| `Device` | 팔레트·펜 데이터·소유자 표시·개인용 형식 같은 장치/소유자 전용 형식을 가진 clip |
| `All` | 모든 clip |

선택한 type의 형식을 하나라도 가진 clip만 최신 순으로 대상이 됩니다. 기본값은 PH1 `Image`, PH2 `Text`, 그 외 행 `All`입니다.

### IF / CONDITION

- `IF = none`: TYPE만으로 clip을 고릅니다. `CONDITION`에 적은 내용은 무시됩니다.
- `IF = regexp`: `CONDITION`에 적은 **정규식**(ECMAScript 문법, 대소문자 구분)이 clip의 텍스트와 일치하는 clip만 대상으로 합니다.
  - 텍스트 안에서 **검색**(`regex_search`)하므로 전체가 일치할 필요는 없습니다. 전체 일치가 필요하면 `^`와 `$`를 쓰세요.
  - clip 텍스트 끝의 줄바꿈은 무시하고 비교합니다.
  - 텍스트가 없는 clip은 일치하지 않습니다.
  - 조건이 비어 있거나 정규식이 올바르지 않으면 handler를 실행하지 않고 상태줄에 알려 줍니다.
- 예: `^Y:\\[^:*?"'<>|$&;!#\x00-\x1f]*$` — `Y:\`로 시작하고 중간에 `:*?"'<>|$&;!#`나 제어문자가 없는 경로 텍스트만 통과시킵니다.

상태줄의 `clip N of M`에서 N, M은 **TYPE과 조건을 모두 통과한 clip** 기준의 순번과 개수입니다.

## 4. HANDLER에 쓸 수 있는 것

`HANDLER` 칸에는 **경로 + 인자**를 한 줄로 적습니다.

| 종류 | 예 | 실행 방식 |
|---|---|---|
| PowerShell 스크립트 | `C:\tools\a.ps1 $clip $type` | `powershell.exe -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File <스크립트> <인자>` (창 숨김) |
| 배치 파일 | `C:\tools\a.cmd $clip` / `a.bat` | `cmd.exe /d /c ""<파일>" <인자>"` (창 숨김) |
| 실행 파일 | `explorer.exe /e, /n, $clip0` | 그 프로그램을 인자와 함께 직접 실행. **`.exe`는 창이 보이게** 실행합니다. |
| 인라인 PowerShell | `Write-Output $type` | 확장자가 위 넷 중 하나가 아니면 입력한 글 전체를 PowerShell 명령으로 실행합니다(창 숨김). |

- 경로에 공백이 있으면 따옴표로 감싸세요: `"C:\My Tools\a.ps1" $clip`. (칸 전체가 실제로 존재하는 파일 경로이면 그대로 인식합니다.)
- `.exe`는 경로 없이 이름만 적으면 `PATH`에서 찾습니다. 파일이 없으면 `실행 파일을 찾을 수 없습니다: …` / `스크립트 파일을 찾을 수 없습니다: …`가 나옵니다.
- 파일 경로가 실제로 있으면 그 파일이 있는 폴더가 **작업 폴더**가 됩니다.
- 최대 **30초**까지 기다리고, 넘으면 종료시키고 `failed (timed out after 30 s)`로 표시합니다.
- 표준 출력/오류는 상태줄의 `log:`에 표시됩니다(최대 400자, 줄바꿈은 ` | `로 이어서 표시).
- `explorer.exe`는 32비트로 실행되는 ClipMaster에서 `System32`로 적어도 항상 `C:\Windows\explorer.exe`로 보정해서 실행합니다.
- 명령줄이 32000자를 넘으면 실행하지 않습니다.

## 5. 변수 ($clip, $type, $clipN)

### 핵심 규칙

> **handler에는 변수로 적은 값만 전달됩니다.** HANDLER 칸(스크립트·exe의 인자, 인라인 PowerShell 명령) 안에 변수를 `$이름` 또는 `%이름%`으로 적으면 실행할 때 값으로 바뀌고, 적지 않은 값은 아무것도 전달되지 않습니다.

예전처럼 `clip type number`가 자동으로 붙지 않습니다. `$clip`을 적지 않으면 임시 폴더도 만들지 않습니다.

### 변수 목록

| 변수 | 값 |
|---|---|
| `$clip` | 버튼이 가리킨 clip(**기본 clip**)을 풀어 놓은 임시 폴더의 경로. 폴더 안에 `text.txt`(UTF-8 텍스트)와 `image.png`(이미지)가 들어 있고, 해당 형식이 없으면 그 파일은 없습니다. 스크립트가 끝나면 폴더는 지워집니다. |
| `$type` | 그 행의 TYPE을 **소문자**로 적은 값: `text`, `image`, `audio`, `html`, `file`, `device`, `all` |
| `$clip0` | 버튼이 가리킨 clip의 **텍스트**(끝의 줄바꿈 제외) |
| `$clip1`, `$clip2`, … `$clip99` | TYPE과 `CONDITION`을 통과한 그다음으로 오래된 clip의 텍스트. `$clip1`이 한 단계 이전, `$clip2`가 두 단계 이전. |

- `$name`과 `%name%` 두 표기는 같은 뜻입니다. 예: `$type`, `%type%`.
- 이름은 대소문자를 구분하지 않습니다(`$CLIP`, `$Type` 가능).
- 뒤에 글자·숫자·밑줄이 더 붙으면 다른 변수로 보고 건드리지 않습니다. `$clip0x`, `$clipboard`는 변환되지 않습니다.
- 위 이름이 아닌 `$`나 `%` 표기(`%PATH%`, `$env:TEMP` 등)는 그대로 둡니다.
- `$clipN`: 해당 clip이 없거나 텍스트가 없거나 **8000자를 넘으면** 실행하지 않고 상태줄에 알려 줍니다. 필요한 clip만 읽으므로 부하는 거의 없습니다.

### 인자 따옴표

- 스크립트·exe의 인자에서 값에 공백·탭·줄바꿈·따옴표가 있으면 **자동으로 따옴표**가 붙고 `\`, `"`도 올바르게 처리됩니다. 직접 `"$clip0"`처럼 감싸도 됩니다.
- `.bat`/`.cmd`는 cmd가 명령으로 해석하는 문자가 `$clipN`에 들어 있으면(`"` `&` `|` `<` `>` `^` `%` `!` 또는 줄바꿈) **실행하지 않고** 상태줄에 알립니다. `$clip`과 `$type`은 이 제한을 받지 않습니다.
- 인라인 PowerShell에서는 변수가 **문자열 변수**(`$clip`, `$type`, `$clip0` …)로 먼저 정의됩니다. clip 내용이 명령으로 실행되지 않으며, `%이름%`은 `${이름}`으로 바뀝니다.
  - 확장자 없이 `explorer /e, /n, $clip0`처럼 적으면 PowerShell 규칙(쉼표는 인자 구분)을 따르므로 `.exe`로 직접 적는 편이 안전합니다.

### 스크립트에서 받는 방법

```powershell
# a.ps1  — HANDLER: C:\tools\a.ps1 $clip $type
param([string]$Clip, [string]$Type)
$text = Get-Content -LiteralPath (Join-Path $Clip 'text.txt') -Raw -Encoding UTF8
```

```bat
:: a.cmd  — HANDLER: C:\tools\a.cmd $clip $type
echo clip folder=%1  type=%2
```

## 6. 실행 결과와 상태줄

실행이 끝나면 `status:` 칸에 아래 내용이 표시됩니다.

```
status: <경로>가 실행되었습니다. success (exit code 0)
clip 3 of 12 (2026-12-10 13:44:13)
command: "C:\Windows\system32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo ... -File "C:\tools\a.ps1" C:\...\clip_123_0 text
log: <스크립트가 출력한 글>
```

| 항목 | 의미 |
|---|---|
| `success` / `failed` | **종료 코드가 0이면 success**, 0이 아니면 failed. 예외는 없습니다. |
| `(exit code N)` | 프로세스 종료 코드. `failed (timed out after 30 s)`는 30초 초과. |
| `clip N of M (날짜)` | TYPE/조건을 통과한 M개 중 N번째 clip, 그 clip의 저장 시각. |
| `command:` | **실제로 실행한 명령줄**. 변수가 모두 값으로 바뀐 상태라서 문제를 추적할 때 가장 먼저 봅니다(400자까지). |
| `log:` | 표준 출력·오류 내용(400자까지). |

- 성공하면 `result` 칸에 가장 최근 텍스트 clip이 표시됩니다(스크립트가 `Set-Clipboard`로 새 clip을 만든 경우 그 결과).
- `explorer.exe`처럼 창을 열고도 종료 코드 1을 돌려주는 프로그램은 `failed (exit code 1)`로 표시될 수 있습니다. 창이 열렸는지로 판단하세요.

## 7. 기본 handler: PH1, PH2

| 행 | TYPE | HANDLER | 하는 일 |
|---|---|---|---|
| PH1 | Image | `…\extract_text.ps1 $clip $type` | clip의 이미지(`image.png`)에서 Windows OCR로 글자를 읽어 클립보드에 복사 |
| PH2 | Text | `…\remove_enter.ps1 $clip $type` | clip의 텍스트(`text.txt`)에서 줄바꿈을 모두 없애고 끝의 공백을 지워 한 줄로 만들어 클립보드에 복사 |

- 두 스크립트는 `CPCP.exe`와 같은 폴더의 `extract_text.ps1`, `remove_enter.ps1`입니다. 같은 이름의 변수로 `param([string]$Clip, [string]$Type)`를 받습니다.
- PH1·PH2는 삭제할 수 없고, 등록된 handler가 **비어 있을 때만** 기본값이 채워집니다.
- 예전 `PasteHandler.json`에 스크립트 경로만 적혀 있던 PH1·PH2는 처음 읽을 때 뒤에 ` $clip $type`을 붙여 자동으로 고치고 파일에도 저장합니다. 인자를 직접 고친 행은 건드리지 않습니다.
- OCR(PH1)은 현재 Windows 프로필 언어의 OCR 엔진을 씁니다. 언어 팩이 없으면 `No OCR language is installed …`가 나옵니다.

## 8. 설정 파일 PasteHandler.json

PH 행의 설정과 PastePlus 단축키 prefix는 `CPCP.exe`와 같은 폴더의 **`PasteHandler.json`** 에 저장됩니다. 설정 탭 `붙여넣기 handler` 그룹의 `PastePlus 설정파일`에 전체 경로가 표시되고, 오른쪽 폴더 버튼을 누르면 탐색기에서 그 파일이 선택됩니다.

### 형식

```json
{
  "hotkey_prefix": "Win",
  "handlers": [
    {
      "type": "Image",
      "if": "none",
      "condition": "",
      "description": "현재 clip image로부터 text 추출",
      "handler": "C:\\CPCP\\extract_text.ps1 $clip $type"
    },
    {
      "type": "Text",
      "if": "regexp",
      "condition": "^Y:\\\\[^:*?\"'<>|$&;!#\\x00-\\x1f]*$",
      "description": "linux에서 Ctrl+F1으로 들어온 path에 대해서 탐색기 띄우기",
      "handler": "C:\\Windows\\explorer.exe /e, /n, $clip0"
    }
  ]
}
```

| 키 | 설명 |
|---|---|
| `hotkey_prefix` | PastePlus 단축키 prefix(`Win`, `Ctrl+Shift` …). 빈 문자열이면 단축키 꺼짐. 항목이 없으면 `Win`. |
| `handlers` | 행의 배열. **배열 순서가 PH1, PH2, PH3 …** 입니다. 최대 16개, 최소 3개 행. |
| `type` | `Text`, `Image`, `Audio`, `HTML`, `File`, `Device`, `All`. 알 수 없는 값이면 PH1은 `Image`, PH2는 `Text`, 그 외는 `All`. |
| `if` | `none` 또는 `regexp`. 그 외는 `none`. |
| `condition` | `if`가 `regexp`일 때의 정규식. |
| `description` | 화면의 `TOOL DESCRIPTION`. |
| `handler` | 화면의 `HANDLER`. |

- 문자열 안의 `\`와 `"`는 JSON 규칙대로 **`\\`, `\"`** 로 적어야 합니다(`C:\tools\a.ps1` → `"C:\\tools\\a.ps1"`).
- 알 수 없는 키는 무시합니다.

### 저장되는 시점

PastePlus 탭에서 고친 내용은 아래 시점에 `PasteHandler.json`에 저장됩니다. **탭만 바꾸면 저장하지 않습니다.**

- ClipMaster 창이 **트레이로 숨겨질 때**
- ClipMaster 창을 **닫을 때**(트레이 아이콘 토글로 닫는 경우 포함)
- 설정 탭에서 **`설정 저장`** 또는 `저장 후 재시작`을 누를 때

### 파일을 직접 고칠 때

- 메모장 등으로 파일을 직접 고쳐 저장하면, PastePlus 탭을 열거나 새 clip이 들어올 때 **다시 읽어서 화면에 반영**합니다.
- 직접 고친 파일이 있으면 프로그램은 그 파일을 덮어쓰지 않습니다(직접 고친 쪽이 우선).
- JSON 형식이 올바르지 않으면 **이전 설정을 유지**하고 상태줄에 `PasteHandler.json을 읽을 수 없어 이전 설정을 유지합니다.`라고 알리며, 고칠 때까지 파일을 덮어쓰지 않습니다.
- 파일이 없으면 기존 `cpcp.ini`의 PH 설정과 PH1·PH2 기본값으로 새로 만듭니다.

## 9. 단축키 (PastePlus 단축키)

PH 버튼을 키보드로 누를 수 있습니다.

> **prefix + F1 = PH1, prefix + F2 = PH2, … prefix + F9 = PH9**

- 기본 prefix는 **`Win`**(Windows 키)입니다. 즉 `Win+F1`이 PH1, `Win+F2`가 PH2입니다. (좌우 Windows 키 모두 인식합니다.)
- **현재 정의된 PH 행까지만** 자동으로 맵핑됩니다. 행이 3개이면 `F1`~`F3`만 동작합니다. 행을 추가/삭제하면 자동으로 따라갑니다.
- 단축키를 누르면 ClipMaster가 **PastePlus 탭**으로 열리고, 그 PH 버튼을 누른 것과 똑같이 실행됩니다(누를 때마다 한 단계씩 오래된 clip으로 넘어가는 것도 같습니다).
- `Win+F1` 같은 조합은 Windows의 기본 동작(도움말 등)보다 ClipMaster가 먼저 가로챕니다.

### 설정 방법

1. **설정 탭 → `붙여넣기 handler` 그룹 → `PastePlus 단축키 (F1,F2,F3, .. F9까지 자동맵핑)`** 칸을 선택합니다.
2. 사용할 modifier 키를 누릅니다. 예를 들어 `Ctrl+Shift+F1`을 누르면 칸에는 **`Ctrl+Shift`만** 입력됩니다(F1은 자동 맵핑 키이므로 입력되지 않습니다).
3. `Ctrl`, `Alt`, `Shift`, `Win`, `CapsLock`을 조합할 수 있습니다.
4. `Backspace`/`Delete`를 누르면 칸이 비워지고 이 단축키 기능이 꺼집니다.
5. **`설정 저장`** 을 누르면 적용되고 `PasteHandler.json`의 `hotkey_prefix`에 저장됩니다. 올바르지 않은 값이면 저장되지 않고 오류가 표시됩니다.

JSON 파일을 직접 고쳐서 `"hotkey_prefix": "Ctrl+Alt"`처럼 설정할 수도 있습니다.

## 10. 예제

### 경로를 탐색기로 열기 (PH3)

| 항목 | 값 |
|---|---|
| TYPE | `Text` |
| IF | `regexp` |
| CONDITION | `^Y:\\[^:*?"'<>\|$&;!#\x00-\x1f]*$` |
| HANDLER | `explorer.exe /e, /n, $clip0` |

`Y:\My Folder` 같은 경로가 클립보드에 있으면 `"C:\Windows\explorer.exe" /e, /n, "Y:\My Folder"`로 실행됩니다. `/n` 뒤의 **쉼표**를 빠뜨리면 경로가 무시됩니다.

### 이미지에서 글자 추출 (PH1)

TYPE `Image`, HANDLER `C:\...\extract_text.ps1 $clip $type`.

### 텍스트를 한 줄로 만들기 (PH2)

TYPE `Text`, HANDLER `C:\...\remove_enter.ps1 $clip $type`.

### 내 스크립트 만들기

TYPE `Text`, HANDLER `C:\tools\upper.ps1 $clip`

```powershell
# C:\tools\upper.ps1
param([string]$Clip)
$text = [IO.File]::ReadAllText((Join-Path $Clip 'text.txt'), [Text.UTF8Encoding]::new($false))
Set-Clipboard -Value $text.ToUpper()
Write-Output 'done'      # 상태줄 log: 에 표시됩니다
```

### 인라인 PowerShell

TYPE `Text`, HANDLER `Set-Clipboard -Value ($clip0.Trim())` — 앞뒤 공백을 지운 텍스트를 다시 클립보드에 넣습니다.

### 현재 clip과 바로 이전 clip을 함께 쓰기

TYPE `Text`, HANDLER `C:\tools\merge.cmd $clip0 $clip1` — 버튼이 가리킨 clip과 그다음 오래된 clip의 텍스트를 인자 두 개로 받습니다.

## 11. 문제 해결

| 증상 | 확인할 것 |
|---|---|
| 아무 일도 안 일어난다 | 상태줄의 `command:`로 실제 실행한 명령줄을 확인하세요. 변수 이름 오타(`$clip` / `$clip0` / `$type`)가 있으면 그대로 남아 있습니다. |
| `explorer`가 열리긴 하는데 지정한 경로가 아니다 | `explorer.exe /e, /n, $clip0`의 `/n` 뒤 **쉼표**를 확인하세요. |
| `failed (exit code 1)`인데 창은 열렸다 | `explorer.exe`는 정상 동작해도 종료 코드 1을 돌려줍니다. |
| `더 오래된 … clip이 없습니다.` | TYPE/IF/CONDITION을 통과한 clip이 더 없습니다. ClipMaster를 한 번 트레이로 숨겼다 다시 열면 가장 최근 clip부터 다시 시작합니다. |
| `$clipN에 해당하는 text clip이 없습니다.` | 그 순번의 clip이 없거나 텍스트가 없습니다. TYPE을 `Text`/`All`로 맞추세요. |
| `$clipN가 8000자를 넘습니다.` | 너무 긴 텍스트는 명령줄로 넘길 수 없습니다. `$clip`(폴더)로 받아 `text.txt`를 읽으세요. |
| `.bat`/`.cmd`가 `…cmd에서 쓸 수 없는 문자…`를 보여 준다 | `$clipN`에 `&` `\|` `<` `>` `^` `%` `!`, 따옴표, 줄바꿈 중 하나가 있습니다. `$clip`(폴더)로 받아 파일에서 읽으세요. |
| `PH#에 등록된 handler가 없습니다.` | HANDLER 칸이 비어 있습니다. |
| `PH#의 CONDITION이 비어 있습니다.` / `정규식이 올바르지 않습니다.` | `IF`가 `regexp`인데 CONDITION이 비었거나 정규식 오류입니다. |
| 고친 handler가 저장되지 않는다 | 저장은 트레이로 숨길 때 / 창을 닫을 때 / `설정 저장` 때 이뤄집니다. 탭 전환만으로는 저장되지 않습니다. |
| 단축키가 안 먹는다 | 설정 탭에서 `설정 저장`을 눌렀는지, 해당 번호의 PH 행이 정의되어 있는지, 다른 프로그램이 같은 키를 쓰는지 확인하세요. |
