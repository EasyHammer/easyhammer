#include "EasyHammer/SteamDetection.h"

#include <fstream>
#include <sstream>
#include <cstring>
#include <vector>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

std::optional<std::filesystem::path> SteamDetection::DetectViaRegistry() {
#ifdef _WIN32
    // HKLM\Software\Valve\Steam -> SteamPath
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\Valve\\Steam", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char path[MAX_PATH] = {};
        DWORD size = sizeof(path);
        if (RegQueryValueExA(hKey, "SteamPath", nullptr, nullptr, (LPBYTE)path, &size) == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            std::filesystem::path steamPath(path);
            auto p2 = SteamDetection::DetectViaLibraryFolders(steamPath / "Steam.exe");
            if (p2) return p2;
        }
        RegCloseKey(hKey);
    }

    // HKCU\Software\Valve\Steam -> SteamPath
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char path[MAX_PATH] = {};
        DWORD size = sizeof(path);
        if (RegQueryValueExA(hKey, "SteamPath", nullptr, nullptr, (LPBYTE)path, &size) == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            std::filesystem::path steamPath(path);
            auto p2 = SteamDetection::DetectViaLibraryFolders(steamPath / "Steam.exe");
            if (p2) return p2;
        }
        RegCloseKey(hKey);
    }
#endif
    return std::nullopt;
}

std::optional<std::filesystem::path> SteamDetection::DetectViaLibraryFolders(
    const std::filesystem::path& steamAppPath) {

    // libraryfolders.vdf is typically at <SteamPath>/steamapps/libraryfolders.vdf
    std::filesystem::path steamDir = steamAppPath.parent_path();
    std::filesystem::path vdfPath = steamDir / "steamapps" / "libraryfolders.vdf";

    std::ifstream file(vdfPath);
    if (!file) return std::nullopt;

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    // Simple VDF parse: look for "path" entries and check for Portal 2
    // Portal 2 app ID is 620
    std::filesystem::path bestPath;

    size_t pos = 0;
    while ((pos = content.find("\"path\"", pos)) != std::string::npos) {
        // Find the value after "path"
        size_t valStart = content.find('"', pos + 7);
        if (valStart == std::string::npos) break;
        size_t valEnd = content.find('"', valStart + 1);
        if (valEnd == std::string::npos) break;

        std::string libPath = content.substr(valStart + 1, valEnd - valStart - 1);
        // Convert forward slashes
        for (auto& c : libPath) if (c == '/') c = '\\';

        std::filesystem::path p2 = std::filesystem::path(libPath) / "steamapps" / "common" / "Portal 2";
        if (IsPortal2Path(p2)) {
            return p2;
        }
        pos = valEnd + 1;
    }

    return std::nullopt;
}

std::optional<std::filesystem::path> SteamDetection::DetectPortal2() {
    // Try registry first (Windows)
    if (auto p = DetectViaRegistry()) return p;

    // Try common default locations
#ifdef _WIN32
    std::vector<std::filesystem::path> commonPaths = {
        "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Portal 2",
        "C:\\Program Files\\Steam\\steamapps\\common\\Portal 2",
        "D:\\SteamLibrary\\steamapps\\common\\Portal 2",
    };
#else
    const char* home = std::getenv("HOME");
    std::string homeStr = home ? home : "";
    std::vector<std::filesystem::path> commonPaths = {
        std::filesystem::path(homeStr) / ".steam" / "steam" / "steamapps" / "common" / "Portal 2",
    };
#endif
    for (const auto& p : commonPaths) {
        if (IsPortal2Path(p)) return p;
    }

    return std::nullopt;
}

bool SteamDetection::IsPortal2Path(const std::filesystem::path& path) {
    return std::filesystem::exists(path / "portal2.exe");
}

std::filesystem::path SteamDetection::Pak01Path(const std::filesystem::path& portal2Dir) {
    return portal2Dir / "portal2" / "pak01_dir.vpk";
}
