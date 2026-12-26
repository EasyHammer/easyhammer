#pragma once

#include <cstdint>
#include <vector>

// Decoded VTF image in RGBA8, top-down rows.
struct VTFImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;

    bool ok() const {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    }
};

// Decode mip 0 of a VTF (Valve Texture Format) 7.x file.
// Supports DXT1/DXT3/DXT5 and common uncompressed formats used by Portal 2.
VTFImage DecodeVTF(const std::vector<unsigned char>& data);
