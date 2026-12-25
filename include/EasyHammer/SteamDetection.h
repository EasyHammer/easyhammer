#pragma once

#include <string>
#include <optional>
#include <filesystem>

// Auto-detect the Windows Steam Portal 2 installation path.
// Strategies (in order):
//   1. Windows Registry: HKLM\Software\Valve\Steam -> SteamPath
//   2. libraryfolders.vdf parsing next to steam.exe
//   3. Manual user setting (stored in App settings)
// Returns the Portal 2 directory containing portal2.exe, or nullopt.
class SteamDetection {
public:
    // Windows-only: read Steam install path from the registry
    static std::optional<std::filesystem::path> DetectViaRegistry();

    // Parse libraryfolders.vdf next to a steam.exe path to find Portal 2
    static std::optional<std::filesystem::path> DetectViaLibraryFolders(
        const std::filesystem::path& steamAppPath);

    // Try all auto-detection methods
    static std::optional<std::filesystem::path> DetectPortal2();

    // Check if a path looks like a Portal 2 install (has portal2.exe)
    static bool IsPortal2Path(const std::filesystem::path& path);

    // Common relative paths to pak01_dir.vpk inside Portal 2
    static std::filesystem::path Pak01Path(const std::filesystem::path& portal2Dir);
};
