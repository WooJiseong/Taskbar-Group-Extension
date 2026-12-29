#pragma once

#include <windows.h>
#include <cstddef>

namespace taskbar_group::standalone {

std::size_t ReadRecoveryStorageString(PCWSTR key, PWSTR buffer, std::size_t buffer_chars);
bool WriteRecoveryStorageString(PCWSTR key, PCWSTR value);

}  // namespace taskbar_group::standalone
