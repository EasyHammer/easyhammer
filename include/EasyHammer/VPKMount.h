#pragma once

#include <string>
#include <vector>
#include <optional>
#include <filesystem>

// A texture entry found inside a VPK archive.
struct VPKTexture {
    std::string name;          // e.g. "brick/brickwall001a"
    std::string materialPath;  // e.g. "materials/brick/brickwall001a.vmt"
    std::string vtfPath;       // e.g. "materials/brick/brickwall001a.vtf"
    int width = 0;
    int height = 0;
};

// Mounts a VPK archive and provides texture browsing.
class VPKMount {
public:
    VPKMount();
    ~VPKMount();

    // Open a VPK file (e.g. pak01_dir.vpk)
    bool Open(const std::filesystem::path& vpkPath);

    // Is the VPK currently open?
    bool IsOpen() const { return packFile_ != nullptr; }

    // List all texture names under materials/ (VTF/VMT pairs)
    std::vector<VPKTexture> ListTextures(const std::string& prefix = "materials/");

    // Read raw VTF entry data (for texture upload in Milestone 3/4)
    std::optional<std::vector<unsigned char>> ReadEntry(const std::string& path) const;

    const std::filesystem::path& path() const { return vpkPath_; }

private:
    std::filesystem::path vpkPath_;
    void* packFile_ = nullptr;  // opaque vpkpp::PackFile pointer
};
