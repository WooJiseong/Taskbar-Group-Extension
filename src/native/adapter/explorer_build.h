#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace taskbar_group {

struct MappedImage {
    std::uint32_t timestamp;
    std::uint32_t size;
    bool operator==(const MappedImage&) const = default;
};

struct ExplorerBuild {
    std::uint32_t build{};
    std::uint32_t revision{};
    // Explorer.exe, Taskbar.dll, Taskbar.View.dll, and the taskbar's WinUI 2 image.
    // These fields describe the loaded x64 images, not the version strings on disk.
    std::array<MappedImage, 4> images{};
    bool operator==(const ExplorerBuild&) const = default;
};

inline constexpr ExplorerBuild target_explorer_build{
    26300, 10251,
    {{
        {0x3514BE30, 0x338000},
        {0x8718CD74, 0x321000},
        {0x6ADFFBF3, 0x99B000},
        {0xA08D75B8, 0x584000},
    }},
};

[[nodiscard]] constexpr bool MatchesExplorerTarget(const ExplorerBuild& build) {
    return build == target_explorer_build;
}

[[nodiscard]] constexpr bool MatchesExplorerProcessTarget(
    std::uint32_t build, std::uint32_t revision, const MappedImage& explorer_image) {
    return build == target_explorer_build.build &&
        revision == target_explorer_build.revision &&
        explorer_image == target_explorer_build.images[0];
}

#ifdef _WIN32
// Reads the current desktop's shell process without changing it. An incomplete
// observation is not a target match and never authorizes a binding.
[[nodiscard]] std::optional<ExplorerBuild> InspectExplorerBuild();

// Early fail-fast check for a newly starting explorer.exe before taskbar modules
// load. Never authorizes taskbar hooks on its own; InspectExplorerBuild() +
// MatchesExplorerTarget() is still required before hooking Taskbar.View.dll.
[[nodiscard]] bool MatchesCurrentExplorerProcessTarget();
#endif

}  // namespace taskbar_group
