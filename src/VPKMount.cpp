#include "EasyHammer/VPKMount.h"

#include <fstream>
#include <cstring>
#include <algorithm>

// Minimal VPK v2 file parser (reads directory entries only).
// Supports listing files under materials/ for texture browsing.
//
// VPK v2 format (simplified):
//   Header:
//     char magic[4]      = "PK02"
//     int32  version     = 2
//     int32  directorySize
//     ...
//   Directory (null-terminated strings, then entry data):
//     char path[...null...]        e.g. "materials/brick"
//     char filename[...null...]    e.g. "brickwall001a"
//     char ext[...null...]         e.g. "vtf"
//     int32  crc
//     int16  preloadData offset
//     int16  preloadSize
//     char preloadData[preloadSize]
//     int16  archiveIndex
//     int32  entryOffset
//     int32  entryLength
//     int16  terminator (0x0000)
//   Terminator: single int16 0x0000 after last entry

struct VPKHeader {
    char magic[4];
    int32_t version;
    int32_t directorySize;
    // ... rest of header skipped
};

static std::string ReadCString(std::ifstream& file) {
    std::string result;
    char c;
    while (file.get(c) && c != '\0') result += c;
    return result;
}

VPKMount::VPKMount() {}

VPKMount::~VPKMount() {}

bool VPKMount::Open(const std::filesystem::path& vpkPath) {
    vpkPath_ = vpkPath;

    std::ifstream file(vpkPath, std::ios::binary);
    if (!file) return false;

    VPKHeader header;
    file.read(reinterpret_cast<char*>(&header), sizeof(VPKHeader));
    if (file.gcount() < (std::streamsize)sizeof(VPKHeader)) return false;

    if (std::strncmp(header.magic, "PK02", 4) != 0) return false;
    if (header.version != 2) return false;

    // directorySize tells us the size of the directory section
    uint32_t dirSize = header.directorySize;
    uint32_t dirStart = sizeof(VPKHeader);

    file.seekg(dirStart, std::ios::beg);

    uint32_t dirEnd = dirStart + dirSize;
    uint32_t pos = dirStart;

    // Parse directory entries
    while (pos < dirEnd) {
        // Read entry: path\0 filename\0 ext\0 ...
        std::string path = ReadCString(file);
        if (path.empty() && file.tellg() >= dirEnd) break;  // terminator

        std::string filename = ReadCString(file);
        std::string ext = ReadCString(file);

        // Skip CRC (4 bytes)
        file.seekg(4, std::ios::cur);
        // Skip preload data offset (2 bytes)
        file.seekg(2, std::ios::cur);
        // Skip preload data size (2 bytes)
        int16_t preloadSize;
        file.read(reinterpret_cast<char*>(&preloadSize), 2);
        // Skip preload data
        file.seekg(preloadSize, std::ios::cur);
        // Skip archive index (2 bytes)
        file.seekg(2, std::ios::cur);
        // Skip entry offset (4 bytes)
        file.seekg(4, std::ios::cur);
        // Skip entry length (4 bytes)
        file.seekg(4, std::ios::cur);
        // Read terminator (2 bytes)
        int16_t terminator;
        file.read(reinterpret_cast<char*>(&terminator), 2);

        pos = (uint32_t)file.tellg();

        (void)terminator;
        (void)filename;
        (void)ext;
    }

    // Store packFile_ as opaque handle (not used in manual parse)
    packFile_ = this;
    return true;
}

std::vector<VPKTexture> VPKMount::ListTextures(const std::string& prefix) {
    std::vector<VPKTexture> textures;
    if (!IsOpen()) return textures;

    std::ifstream file(vpkPath_, std::ios::binary);
    if (!file) return textures;

    VPKHeader header;
    file.read(reinterpret_cast<char*>(&header), sizeof(VPKHeader));

    uint32_t dirStart = sizeof(VPKHeader);
    uint32_t dirEnd = dirStart + header.directorySize;
    file.seekg(dirStart, std::ios::beg);

    while ((uint32_t)file.tellg() < dirEnd) {
        std::string path = ReadCString(file);
        if (path.empty()) break;

        std::string filename = ReadCString(file);
        std::string ext = ReadCString(file);

        // Skip CRC + preload offset + preload size
        file.seekg(4 + 2 + 2, std::ios::cur);
        int16_t preloadSize;
        file.read(reinterpret_cast<char*>(&preloadSize), 2);
        file.seekg(preloadSize, std::ios::cur);
        // Skip archive index + offset + length
        file.seekg(2 + 4 + 4, std::ios::cur);
        int16_t terminator;
        file.read(reinterpret_cast<char*>(&terminator), 2);

        // Only process materials/*.vtf files
        if (ext == "vtf") {
            std::string fullPath = path + "/" + filename + "." + ext;
            if (fullPath.find(prefix) == 0) {
                VPKTexture tex;
                // Strip "materials/" prefix and ".vtf" extension for display name
                std::string displayName = fullPath;
                if (displayName.find(prefix) == 0)
                    displayName.erase(0, prefix.size());
                if (displayName.size() > 4 && displayName.substr(displayName.size() - 4) == ".vtf")
                    displayName.erase(displayName.size() - 4);
                // Replace backslashes with forward slashes for consistency
                std::replace(displayName.begin(), displayName.end(), '\\', '/');
                tex.name = displayName;
                tex.vtfPath = fullPath;
                tex.materialPath = fullPath.substr(0, fullPath.size() - 4) + ".vmt";
                textures.push_back(std::move(tex));
            }
        }
    }

    // Sort alphabetically
    std::sort(textures.begin(), textures.end(),
              [](const VPKTexture& a, const VPKTexture& b) { return a.name < b.name; });

    return textures;
}

std::optional<std::vector<unsigned char>> VPKMount::ReadEntry(const std::string& path) const {
    (void)path;
    return std::nullopt;  // not implemented in manual parser
}
