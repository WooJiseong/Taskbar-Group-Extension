# Taskbar Group Extension

Windows 11 기본 작업 표시줄 안에서 앱 그룹을 네이티브 인라인으로 펼치는 확장 프로젝트입니다.

## 아키텍처

- **네이티브 코어 (`src/native/`)**: 빌드 검증(`adapter/`), 멀티 그룹 레이아웃·투영(`layout/`), 호버·잠금·드래그 상태 머신(`interaction/`), 상태 집계·복구 가드(`runtime/`), 공유 JSON 스키마 검증·원자적 저장(`settings/`).
- **Windows 11 어댑터 (`tools/windhawk/`)**: [taskbar-group-extension.wh.cpp](tools/windhawk/taskbar-group-extension.wh.cpp) 진입점과 6개 역할별 모듈(`tools/windhawk/ext/`: `runtime_helpers`, `icon_renderer`, `presentation_state`, `visuals_and_layout`, `animation_and_bounds`, `drag_and_interaction`).
  - `Taskbar.View.dll` 원본 레이아웃(`ArrangeOverride`)·버튼 생명주기·`UpdateTaskGroupBounds`를 연동해 Windows 11 기본 미리보기·Jump List 정렬(`1px` 오차)·`KeySpline(0.1, 0.9, 0.2, 1.0)` 스위칭 애니메이션·2×2 합성 앱 아이콘/단색 배지/커스텀 이미지(`%LOCALAPPDATA%\TaskbarGroupExtension\icons\`)·드래그 상단 4아이콘 팝업·Explorer 재시작 자동 복원을 제공합니다.
  - Windows 기본 작업 표시줄 고정(pin)이나 바로가기 파일을 수정하지 않습니다.
- **공유 설정·관리 앱 (`schemas/`, `src/shared/`, `src/manager/`)**: `%LOCALAPPDATA%\TaskbarGroupExtension\settings\settings.json` 단일 진실 공급원(UTF-8 JSON, 최대 256 KiB / 256항목, `write.lock` + 원자적 교체)과 WinUI 3 관리 앱(Gate 2/3 연동 예정).

## 빌드 및 테스트

### C++ 단위 테스트 (CMake 3.20+, C++20/23)

첫 구성 시 체크섬을 고정한 `nlohmann/json v3.12.0`(MIT)을 가져옵니다.

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### C# 설정 테스트 및 WinUI 3 관리 앱 (.NET 10 SDK)

```powershell
dotnet run --project tests/managed/TaskbarGroup.Settings.Tests.csproj -c Release
dotnet run --project src/manager/TaskbarGroup.Manager.csproj -c Release
```

### Windhawk 확장 DLL 빌드 및 실행 (Windows 11 x64, 포터블 Windhawk 1.7.3)

```powershell
.\tools\windhawk\Build-Extension.ps1 -WindhawkPortable <WindhawkPortable> -OutputDll <OutputDll> -NlohmannIncludeDir <NlohmannIncludeDir>
.\tools\windhawk\Set-TaskbarGroupExtension.ps1 -Action Start -WindhawkPortable <WindhawkPortable> -ExtensionDll <OutputDll> -AllowEmptyStart
.\tools\windhawk\Set-TaskbarGroupExtension.ps1 -Action Stop -WindhawkPortable <WindhawkPortable>
```

## 검증 현황 (대상 환경: Windows 11 Education 26H2, OS Build `26300.10251` x64)

| Gate | 상태 | 핵심 검증 근거 |
|---|---|---|
| **Gate 0 (`N01–N13`)** | **PASS** | `Test-VM`(`26300.10251`, `0.28`) 자동화 + 사용자 수동 확인 완료 (네이티브 미리보기·Jump List·창 전환·미고정 앱 수명주기·Explorer 재시작 자동 복원·빌드/손상 설정 fail-closed·정상 중지) |
| **Gate 1 (`C01–C11`)** | **PASS** | `Test-VM`(`26300.10251`, `0.39`) C++ 단위 6종·C# 설정 테스트·라이브 드래그/멀티 그룹 스위트 + 사용자 수동 확인 완료 (0-그룹 시작, 동등 피어 50% 스위칭, `KeySpline` 네이티브 애니메이션, Jump List `1px` 정렬, `850ms` 드래그 후 호버 유예) |
| **Gate 2 (`F01–F10`, `S01–S06`)** | **진행 중 (`0.45`)** | `F01` 2×2 합성 앱 아이콘·통합 Fluent `Flyout` 컨텍스트 메뉴(첫 클릭 즉시 응답·인플레이스 그룹 이름 변경 & Notion 2탭 이모지/아이콘 피커 전환·커스텀 이미지·누락 폴백), 재정렬 시 이모지 보존, 드래그 상단 4아이콘 팝업, 펼친 그룹 통합 Fluent 캡슐 트레이·내부 앱 `0.86×` 크기/간격 축소 자동 검증 통과(`0.45` Gate 2 + Gate 1 Drag/Milestone 1A 전 항목 PASS, 실사용 확인 대기). `F02–F10`, `S01–S06`는 `NOT TESTED` |
| **Gate 3 (독립 배포)** | `NOT TESTED` | Windhawk 비의존 독립 로더 및 설치/롤백/제거 |
| **Public Repository Gate (`P01–P08`)** | **PASS** | 합성 카나리 11/11 self-test·게시 후보 Git index/history/reflog·allowlist dry-run ZIP·격리 CI dry-run 로그·전체 이력 PII/비밀값 감사 통과 + 사용자 승인 후 `WooJiseong/Taskbar-Group-Extension` 공개 게시 및 첫 GitHub Actions CI(`52285851179`, Windows C++ CMake/CTest + C# .NET 10, 공개 artifact 0건) 통과 |
