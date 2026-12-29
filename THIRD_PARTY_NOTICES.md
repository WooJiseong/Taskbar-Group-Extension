# Third-Party Notices

Taskbar Group Extension incorporates or builds against the following open-source libraries:

## 1. nlohmann/json (v3.12.0)
- **URL**: https://github.com/nlohmann/json
- **License**: MIT License
- **Copyright**: Copyright (c) 2013-2025 Niels Lohmann
- **Usage**: Shared JSON schema parsing and serialization (`src/native/settings/`, `src/standalone/symbol_resolver.cpp`).

## 2. MinHook (v1.3.3)
- **URL**: https://github.com/TsudaKageyu/minhook
- **License**: BSD 2-Clause "Simplified" License
- **Copyright**: Copyright (C) 2009-2017 Tsuda Kageyu. All rights reserved.
- **Usage**: Standalone x64 inline function hooking inside `TaskbarGroupExtension.dll` (Gate 3 Windhawk-free build).

```text
Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

 1. Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.
 2. Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in the
    documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## 3. Windows App SDK / .NET Runtime (Manager App)
- **URL**: https://github.com/microsoft/WindowsAppSDK
- **License**: MIT License / Microsoft Software License Terms for Windows App SDK redistributables
- **Usage**: Self-contained WinUI 3 settings management application (`TaskbarGroup.Manager.exe`).
