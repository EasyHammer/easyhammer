#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// A texture entry found inside a VPK archive.
struct VPKTexture {
    std::string name;          // e.g. "brick/brickwall001a"
    std::string materialPath;  // e.g. "materials/brick/brickwall001a.vmt"
    std::string vtfPath;       // e.g. "materials/brick/brickwall001a.vtf"
    int width = 0;
    int height = 0;
};

// Standalone VPK v1/v2 archive reader (works on Windows and Linux).
// Reads the directory tree and can extract entries from the _dir file or any
// numbered archive chunk (_000.vpk, _001.vpk, ...).
class VPKMount {
public:
    VPKMount();
    ~VPKMount();

    // Open a VPK file (e.g. pak01_dir.vpk)
    bool Open(const std::filesystem::path& vpkPath);

    // Is the VPK currently open?
    bool IsOpen() const { return open_; }

    // List all texture names under materials/ (VTF entries)
    std::vector<VPKTexture> ListTextures(const std::string& prefix = "materials/");

    // Read raw entry data (e.g. a VTF file) by its path inside the VPK
    // (e.g. "materials/brick/brickwall001a.vtf")
    std::optional<std::vector<unsigned char>> ReadEntry(const std::string& path) const;

    const std::filesystem::path& path() const { return vpkPath_; }

    // Number of entries in the directory tree
    std::size_t EntryCount() const { return entries_.size(); }

private:
    struct Entry {
        uint16_t archiveIndex = 0x7fff;  // 0x7fff = stored in the _dir file
        uint32_t offset = 0;             // relative to file data section / archive start
        uint32_t length = 0;             // bytes stored in the archive, excluding preload bytes
        std::vector<unsigned char> preload;
    };

    static std::string NormalizePath(std::string p);
    std::filesystem::path ArchivePath(uint16_t archiveIndex) const;

    std::filesystem::path vpkPath_;
    std::filesystem::path basePath_;  // path without "_dir.vpk" / ".vpk"
    std::unordered_map<std::string, Entry> entries_;
    uint64_t dataOffset_ = 0;         // header size + directory tree size
    bool open_ = false;
};
