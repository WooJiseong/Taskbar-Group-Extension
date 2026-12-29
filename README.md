# Taskbar Group Extension

Windows 11 기본 작업 표시줄 안에서 앱 그룹을 네이티브 인라인으로 펼치는 독립 실행 확장 프로그램입니다.  
Windhawk나 관리자 권한 없이 사용자 영역(`%LOCALAPPDATA%`)에만 설치되며, Windows 기본 작업 표시줄 고정(pin)이나 바로가기 파일을 수정하지 않습니다.

## 설치 및 사용 (Windows 11 x64, 관리자 권한 불필요)

### 방법 1: 독립 설치기 (`Setup.exe`, 권장)

1. [GitHub Releases](https://github.com/WooJiseong/Taskbar-Group-Extension/releases)에서 `TaskbarGroupExtension-v0.46.0-beta-win-x64-Setup.exe`를 다운로드해 실행합니다.
   - 설치 위치: `%LOCALAPPDATA%\Programs\TaskbarGroupExtension\`
   - 시작 메뉴 바로가기, 로그인 자동 실행(`HKCU\...\Run`), `Windows 설정 → 앱 → 설치된 앱` 제거 항목이 자동 등록됩니다.
   - 설치 직후 기존 `explorer.exe`에 즉시 핫-어태치되며, 작업 표시줄에서 앱 아이콘을 다른 앱 위에 `0.4초` 겹쳐 드롭하면 첫 그룹이 생성됩니다.
2. 제거 및 원복: `Windows 설정 → 앱 → 설치된 앱`에서 **Taskbar Group Extension** 제거(또는 `Uninstall.exe --uninstall`)를 누르면 탐색기 재시작 없이 DLL을 언로드하고 Windows 기본 작업 표시줄로 원복합니다. 사용자 설정(`%LOCALAPPDATA%\TaskbarGroupExtension\settings\settings.json`)은 보존됩니다(`--purge-data`로 명시 삭제 가능).

### 방법 2: 포터블 패키지 (`Portable.zip`)

1. `TaskbarGroupExtension-v0.46.0-beta-win-x64-Portable.zip` 압축을 해제합니다.
2. `Start-TaskbarGroupExtension.cmd`로 시작, `Stop-TaskbarGroupExtension.cmd`로 탐색기 무재시작 중지, `TaskbarGroup.Manager.exe`로 설정 관리 앱을 실행할 수 있습니다.

### 주요 기능

- **네이티브 인라인 그룹**: Windows 11 기본 미리보기·Jump List 정렬(`1px` 오차)·`KeySpline(0.1, 0.9, 0.2, 1.0)` 스위칭 애니메이션·펼친 그룹 통합 Fluent 캡슐 트레이(`0.86×` 내부 앱 축소).
- **통합 Fluent 우클릭 메뉴 (`Flyout`)**: 그룹 이름 인플레이스 변경, Notion 스타일 2탭 이모지/아이콘 피커 및 커스텀 이미지, 일괄 실행(`▶ 모두 실행`)·일괄 종료(`✕ 모두 종료`, 정상 `WM_CLOSE`)와 분리된 잠금 토글(`[🔓]`/`[🔒]`), `⚙ 설정`에서 WinUI 3 관리 앱 실행.
- **알림/주의 전파 (`F02`)**: 접힌 그룹에 합산 숫자를 표시하지 않고 우상단 Fluent 알림 점과 주의 하이라이트를 표시합니다(`RegisterShellHookWindow` `HSHELL_FLASH` + XAML VisualState 연동).
- **오버플로우 보호 (`F05`)**: 작업 표시줄 너비 초과 시 다른 확장 그룹을 자동 접고, 단일 그룹 초과 시 내부 `<`/`>` 버튼과 마우스 휠 스크롤을 활성화합니다.
- **안전 설계 (Fail-Closed)**: 미지원 OS 빌드·PDB 심볼 불일치·손상된 설정·크래시 루프 감지 시 네이티브 작업 표시줄만 유지하며, `TaskbarGroupHost.exe`는 유휴 CPU `0%`로 대기하다가 Explorer 재시작 시 그룹을 자동 복원합니다(`N11`).

## 아키텍처

- **네이티브 코어 (`src/native/`)**: 빌드 검증(`adapter/`), 멀티 그룹 레이아웃·오버플로우 윈도우(`layout/`), 호버·잠금·드래그 상태 머신(`interaction/`), 상태 집계·일괄 작업·복구 가드(`runtime/`), 공유 JSON 스키마 검증·원자적 저장(`settings/`).
- **독립 실행 로더 및 설치기 (`src/standalone/`, `tools/standalone/`)**:
  - `TaskbarGroupHost.exe`: 비관리자 사용자 세션 부트스트래퍼(`0%` 유휴 CPU `WaitForMultipleObjects`, Explorer 재시작 자동 재부착, `--once`/`--stop`/`--status`/`--resolve-symbols`/`--install-autostart`).
  - `symbol_resolver`: PE64 CodeView `RSDS` 파서 + Windows 기본 `WinHTTP`·`dbghelp.dll` 기반 온디맨드 PDB 심볼 캐시(`%LOCALAPPDATA%\TaskbarGroupExtension\cache\symbols\`, `symsrv.dll`/Windhawk 불필요).
  - `platform_shim.h` + `standalone_dll_main.cpp`: MinHook v1.3.3(BSD-2-Clause) 기반 후킹 및 `FreeLibraryAndExitThread` 탐색기 무재시작 언로드.
  - `setup_main.cpp`: 비관리자 자기압축해제 설치/제거기(`TaskbarGroupSetup.exe` / 2 MB 슬림 `Uninstall.exe`).
- **Windows 11 어댑터 (`tools/windhawk/`)**: [taskbar-group-extension.wh.cpp](tools/windhawk/taskbar-group-extension.wh.cpp)와 6개 역할별 모듈(`tools/windhawk/ext/`). 독립 빌드(`TGX_STANDALONE`)와 Windhawk 개발 빌드를 동일 코드베이스로 지원합니다.
- **공유 설정·관리 앱 (`schemas/`, `src/shared/`, `src/manager/`)**: `%LOCALAPPDATA%\TaskbarGroupExtension\settings\settings.json` 단일 진실 공급원(UTF-8 JSON, 최대 256 KiB / 256항목, `write.lock` + 원자적 교체)과 Self-contained `.NET 10` WinUI 3 관리 앱(`TaskbarGroup.Manager.exe`).

## 소스에서 빌드 및 테스트

### C++ 단위 테스트 (CMake 3.20+, C++20/23)

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### C# 설정 테스트 및 WinUI 3 관리 앱 (.NET 10 SDK)

```powershell
dotnet run --project tests/managed/TaskbarGroup.Settings.Tests.csproj -c Release
dotnet build src/manager/TaskbarGroup.Manager.csproj -c Release -r win-x64
```

### Gate 3 독립 배포 패키지 빌드 (`Setup.exe` + `Portable.zip` + `SHA256SUMS.txt`)

```powershell
.\tools\standalone\Package-Release.ps1 `
  -Version 0.46.0-beta `
  -CompilerBin <LLVM-MinGW-Bin> `
  -NlohmannIncludeDir <NlohmannIncludeDir> `
  -MinHookDir <MinHook133Dir> `
  -OutputDir <ReleaseOutDir> `
  -DotnetExe dotnet
```

## 검증 현황 및 호환성 매트릭스

- **호환성 정책**: Windows 11 x64 (`Build >= 22621`)에서 런타임 `Taskbar.View.dll` PDB 심볼 10종 및 XAML 계약 검증 통과 시 활성화, 불일치 시 Fail-Closed(네이티브 유지).
- **실기 검증 OS 빌드**: Windows 11 Education 26H2, OS Build `26300.10251` (x64, 단일 모니터 100% DPI).

| Gate | 상태 | 핵심 검증 근거 |
|---|---|---|
| **Gate 0 (`N01–N13`)** | **PASS** | `26300.10251` 자동화 + 수동 확인 (네이티브 미리보기·Jump List·창 전환·미고정 앱·Explorer 재시작 자동 복원·빌드/손상 설정 fail-closed·정상 중지) |
| **Gate 1 (`C01–C11`)** | **PASS** | C++ 단위 6종·C# 설정 테스트·라이브 드래그/멀티 그룹 스위트 + 수동 확인 (0-그룹 시작, 동등 피어 50% 스위칭, `KeySpline` 애니메이션, Jump List `1px` 정렬) |
| **Gate 2 (`F01–F10`, `S01–S06`)** | **PASS (단일 모니터 100% DPI 범위)** | `F01`(아이콘·통합 Flyout·피커·트레이), `F02`(`HSHELL_FLASH` 알림 점·주의 하이라이트, 합산 숫자 없음), `F03/F04`(일괄 실행·정상 `WM_CLOSE`·분리 잠금 영속성), `F05`(유닛 오버플로우 스크롤 + 라이브 멀티 그룹 펼침/접힘), `F06/F07`(Flyout `⚙ 설정`→Manager 실행·종료 후 확장 독립 유지), `S01`(크래시 루프 가드), `S02`(손상 설정 fail-closed/복구), `S03`(백업 내보내기/가져오기), `S04`(유휴 CPU `0%`, 호스트 RAM `8.6 MB`). 물리 멀티 모니터(`F08`) 및 고배율 `125%/150%`(`F09`)는 단일 모니터 100% DPI VM 한계로 `NOT TESTED` |
| **Gate 3 (독립 배포)** | **PASS** | Windhawk 프로세스 `0`개 환경에서 `Setup.exe --silent` 비관리자 설치, `Taskbar.View.dll` PDB 10/10 캐시, 즉시 핫-어태치, Gate 2 전체 기능, Explorer 재시작 자동 재부착(`N11`), 업그레이드 설정 보존, `--stop` 및 `Uninstall.exe --uninstall --silent` 탐색기 무재시작 언로드·완전 제거·설정 보존 22/22 항목 PASS |
| **Public Repository & Release Gate (`P01–P08`)** | **PASS** | Git 이력/인덱스 PII·비밀값 감사, 명시 allowlist(515개) 기반 `Portable.zip`/`Setup.exe` P04 검증, GitHub Actions Windows CI 통과 |

## 라이선스 및 고지

- 본 프로젝트는 [MIT License](LICENSE)로 배포됩니다.
- 서드파티 오픈소스 고지(`nlohmann/json`, `MinHook v1.3.3`, Windows App SDK)는 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)를 참고하세요.
