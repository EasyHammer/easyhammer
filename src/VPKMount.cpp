#include "EasyHammer/VPKMount.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>

// Standalone VPK v1/v2 parser.
//
// VPK v2 header (little-endian):
//   uint32 signature        = 0x55AA1234
//   uint32 version          = 2
//   uint32 treeSize         (size of the directory tree)
//   uint32 fileDataSectionSize
//   uint32 archiveMD5SectionSize
//   uint32 otherMD5SectionSize
//   uint32 signatureSectionSize
// VPK v1 header is only the first 3 fields (12 bytes).
//
// Directory tree (immediately after the header), grouped extension -> path -> name:
//   loop: extension\0 (empty string ends the tree)
//     loop: path\0 (empty string ends this extension)
//       loop: name\0 (empty string ends this path)
//         uint32 crc
//         uint16 preloadBytes
//         uint16 archiveIndex   (0x7fff = stored in the _dir file)
//         uint32 entryOffset    (relative to data section for _dir, else archive start)
//         uint32 entryLength    (bytes stored in the archive, excluding preload bytes)
//         uint16 terminator     (must be 0xffff)
//         uint8  preloadData[preloadBytes]
//
// " " (a single space) is used for the empty extension/path.

namespace {

constexpr uint32_t VPK_SIGNATURE = 0x55AA1234;
constexpr uint16_t VPK_DIR_INDEX = 0x7fff;
constexpr uint16_t VPK_ENTRY_TERM = 0xffff;

class TreeReader {
public:
    explicit TreeReader(const std::vector<unsigned char>& data) : data_(data) {}

    bool ok() const { return ok_; }
    bool atEnd() const { return pos_ >= data_.size(); }

    std::string readString() {
        size_t start = pos_;
        while (pos_ < data_.size() && data_[pos_] != 0) ++pos_;
        if (pos_ >= data_.size()) { ok_ = false; return {}; }
        std::string s(reinterpret_cast<const char*>(data_.data()) + start, pos_ - start);
        ++pos_;  // skip null terminator
        return s;
    }

    uint16_t readU16() {
        if (pos_ + 2 > data_.size()) { ok_ = false; return 0; }
        uint16_t v = static_cast<uint16_t>(data_[pos_]) |
                     (static_cast<uint16_t>(data_[pos_ + 1]) << 8);
        pos_ += 2;
        return v;
    }

    uint32_t readU32() {
        if (pos_ + 4 > data_.size()) { ok_ = false; return 0; }
        uint32_t v = static_cast<uint32_t>(data_[pos_]) |
                     (static_cast<uint32_t>(data_[pos_ + 1]) << 8) |
                     (static_cast<uint32_t>(data_[pos_ + 2]) << 16) |
                     (static_cast<uint32_t>(data_[pos_ + 3]) << 24);
        pos_ += 4;
        return v;
    }

    std::vector<unsigned char> readBytes(size_t count) {
        std::vector<unsigned char> out;
        if (pos_ + count > data_.size()) { ok_ = false; return out; }
        out.assign(data_.begin() + static_cast<std::ptrdiff_t>(pos_),
                   data_.begin() + static_cast<std::ptrdiff_t>(pos_ + count));
        pos_ += count;
        return out;
    }

    void skip(size_t count) {
        if (pos_ + count > data_.size()) { ok_ = false; return; }
        pos_ += count;
    }

private:
    const std::vector<unsigned char>& data_;
    size_t pos_ = 0;
    bool ok_ = true;
};

bool ReadExact(std::ifstream& f, char* dst, std::streamsize count) {
    f.read(dst, count);
    return f.gcount() == count;
}

}  // namespace

VPKMount::VPKMount() = default;
VPKMount::~VPKMount() = default;

std::string VPKMount::NormalizePath(std::string p) {
    std::replace(p.begin(), p.end(), '\\', '/');
    std::transform(p.begin(), p.end(), p.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    while (!p.empty() && p.front() == '/') p.erase(p.begin());
    return p;
}

std::filesystem::path VPKMount::ArchivePath(uint16_t archiveIndex) const {
    char suffix[16];
    std::snprintf(suffix, sizeof(suffix), "_%03u.vpk", static_cast<unsigned>(archiveIndex));
    return std::filesystem::path(basePath_.string() + suffix);
}

bool VPKMount::Open(const std::filesystem::path& vpkPath) {
    open_ = false;
    entries_.clear();
    vpkPath_ = vpkPath;
    basePath_.clear();
    dataOffset_ = 0;

    std::ifstream file(vpkPath, std::ios::binary);
    if (!file) return false;

    // Read v1 header (3 x uint32).
    unsigned char hdr[12];
    if (!ReadExact(file, reinterpret_cast<char*>(hdr), sizeof(hdr))) return false;

    uint32_t signature = static_cast<uint32_t>(hdr[0]) |
                         (static_cast<uint32_t>(hdr[1]) << 8) |
                         (static_cast<uint32_t>(hdr[2]) << 16) |
                         (static_cast<uint32_t>(hdr[3]) << 24);
    uint32_t version = static_cast<uint32_t>(hdr[4]) |
                       (static_cast<uint32_t>(hdr[5]) << 8) |
                       (static_cast<uint32_t>(hdr[6]) << 16) |
                       (static_cast<uint32_t>(hdr[7]) << 24);
    uint32_t treeSize = static_cast<uint32_t>(hdr[8]) |
                        (static_cast<uint32_t>(hdr[9]) << 8) |
                        (static_cast<uint32_t>(hdr[10]) << 16) |
                        (static_cast<uint32_t>(hdr[11]) << 24);

    if (signature != VPK_SIGNATURE) return false;
    if (version != 1 && version != 2) return false;

    uint64_t headerSize = 12;
    if (version == 2) {
        unsigned char hdr2[16];
        if (!ReadExact(file, reinterpret_cast<char*>(hdr2), sizeof(hdr2))) return false;
        headerSize = 28;
    }

    if (treeSize == 0) return false;
    if (headerSize + static_cast<uint64_t>(treeSize) > std::filesystem::file_size(vpkPath))
        return false;

    // Read the whole directory tree into memory.
    std::vector<unsigned char> tree(treeSize);
    file.seekg(static_cast<std::streamoff>(headerSize), std::ios::beg);
    if (!ReadExact(file, reinterpret_cast<char*>(tree.data()), static_cast<std::streamsize>(treeSize)))
        return false;

    TreeReader r(tree);

    // Directory tree: extension -> path -> name -> entry.
    while (true) {
        std::string ext = r.readString();
        if (!r.ok() || ext.empty()) break;

        while (true) {
            std::string path = r.readString();
            if (!r.ok() || path.empty()) break;

            while (true) {
                std::string name = r.readString();
                if (!r.ok() || name.empty()) break;

                Entry entry;
                (void)r.readU32();  // CRC32 (unused)
                uint16_t preloadSize = r.readU16();
                entry.archiveIndex = r.readU16();
                entry.offset = r.readU32();
                entry.length = r.readU32();
                uint16_t terminator = r.readU16();
                if (!r.ok() || terminator != VPK_ENTRY_TERM) return false;
                if (preloadSize > 0) {
                    entry.preload = r.readBytes(preloadSize);
                    if (!r.ok()) return false;
                }

                // Single space means "no extension" / "root directory".
                std::string dirPart = (path == " ") ? std::string() : path;
                std::string leaf = (ext == " ") ? name : (name + "." + ext);
                std::string full = dirPart.empty() ? leaf : (dirPart + "/" + leaf);
                full = NormalizePath(full);

                entries_.insert_or_assign(full, std::move(entry));
            }
        }
    }

    if (!r.ok()) return false;

    // Compute the base path (strip .vpk and trailing _dir) for numbered archives.
    std::filesystem::path dir = vpkPath.parent_path();
    std::string stem = vpkPath.stem().string();
    const std::string dirSuffix = "_dir";
    if (stem.size() > dirSuffix.size() &&
        stem.compare(stem.size() - dirSuffix.size(), dirSuffix.size(), dirSuffix) == 0) {
        stem.erase(stem.size() - dirSuffix.size());
    }
    basePath_ = dir / stem;

    dataOffset_ = headerSize + static_cast<uint64_t>(treeSize);
    open_ = true;
    return true;
}

std::vector<VPKTexture> VPKMount::ListTextures(const std::string& prefix) {
    std::vector<VPKTexture> textures;
    if (!open_) return textures;

    const std::string normPrefix = NormalizePath(prefix);
    for (const auto& [fullPath, entry] : entries_) {
        (void)entry;
        if (fullPath.size() <= normPrefix.size() ||
            fullPath.compare(0, normPrefix.size(), normPrefix) != 0) {
            continue;
        }
        if (fullPath.size() < 4 ||
            fullPath.compare(fullPath.size() - 4, 4, ".vtf") != 0) {
            continue;
        }

        VPKTexture tex;
        tex.vtfPath = fullPath;
        tex.materialPath = fullPath.substr(0, fullPath.size() - 4) + ".vmt";
        tex.name = fullPath.substr(normPrefix.size(), fullPath.size() - normPrefix.size() - 4);
        textures.push_back(std::move(tex));
    }

    std::sort(textures.begin(), textures.end(),
              [](const VPKTexture& a, const VPKTexture& b) { return a.name < b.name; });

    return textures;
}

std::optional<std::vector<unsigned char>> VPKMount::ReadEntry(const std::string& path) const {
    if (!open_) return std::nullopt;

    const std::string key = NormalizePath(path);
    auto it = entries_.find(key);
    if (it == entries_.end()) return std::nullopt;

    const Entry& entry = it->second;
    const size_t preloadCount = entry.preload.size();
    if (entry.length > std::vector<unsigned char>().max_size() - preloadCount) return std::nullopt;
    const size_t totalLength = preloadCount + entry.length;
    if (totalLength == 0) return std::vector<unsigned char>{};

    std::vector<unsigned char> out(totalLength, 0);
    if (preloadCount > 0) {
        std::memcpy(out.data(), entry.preload.data(), preloadCount);
    }

    if (entry.length == 0) return out;

    if (entry.archiveIndex == VPK_DIR_INDEX) {
        std::ifstream file(vpkPath_, std::ios::binary);
        if (!file) return std::nullopt;
        const uint64_t offset = dataOffset_ + static_cast<uint64_t>(entry.offset);
        file.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        if (!ReadExact(file, reinterpret_cast<char*>(out.data() + preloadCount),
                       static_cast<std::streamsize>(entry.length))) {
            return std::nullopt;
        }
    } else {
        std::ifstream archive(ArchivePath(entry.archiveIndex), std::ios::binary);
        if (!archive) return std::nullopt;
        archive.seekg(static_cast<std::streamoff>(entry.offset), std::ios::beg);
        if (!ReadExact(archive, reinterpret_cast<char*>(out.data() + preloadCount),
                       static_cast<std::streamsize>(entry.length))) {
            return std::nullopt;
        }
    }

    return out;
}
