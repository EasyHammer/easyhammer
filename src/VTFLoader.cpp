#include "EasyHammer/VTFLoader.h"

#include <algorithm>
#include <cstring>

namespace {

uint16_t Rd16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int Div4Up(int v) { return (v + 3) / 4; }

// Format enums from VTF spec
enum : uint32_t {
    FMT_RGBA8888 = 0,
    FMT_ABGR8888 = 1,
    FMT_RGB888 = 2,
    FMT_BGR888 = 3,
    FMT_RGB565 = 4,
    FMT_I8 = 5,
    FMT_A8 = 8,
    FMT_ARGB8888 = 11,
    FMT_BGRA8888 = 12,
    FMT_DXT1 = 13,
    FMT_DXT3 = 14,
    FMT_DXT5 = 15,
    FMT_BGRX8888 = 16,
    FMT_BGR565 = 17,
    FMT_BGRA4444 = 19,
    FMT_DXT1_ONEBITALPHA = 20,
    FMT_BGRA5551 = 21,
};

int MipSize(int w, int h, uint32_t fmt) {
    if (w <= 0 || h <= 0) return 0;
    switch (fmt) {
        case FMT_DXT1:
        case FMT_DXT1_ONEBITALPHA:
            return Div4Up(w) * Div4Up(h) * 8;
        case FMT_DXT3:
        case FMT_DXT5:
            return Div4Up(w) * Div4Up(h) * 16;
        case FMT_RGBA8888:
        case FMT_ABGR8888:
        case FMT_ARGB8888:
        case FMT_BGRA8888:
        case FMT_BGRX8888:
            return w * h * 4;
        case FMT_RGB888:
        case FMT_BGR888:
            return w * h * 3;
        case FMT_RGB565:
        case FMT_BGR565:
        case FMT_BGRA4444:
        case FMT_BGRA5551:
            return w * h * 2;
        case FMT_I8:
        case FMT_A8:
            return w * h;
        default:
            return 0;
    }
}

void DecodeRGB565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
    int rv = (c >> 11) & 0x1F;
    int gv = (c >> 5) & 0x3F;
    int bv = c & 0x1F;
    r = static_cast<uint8_t>((rv << 3) | (rv >> 2));
    g = static_cast<uint8_t>((gv << 2) | (gv >> 4));
    b = static_cast<uint8_t>((bv << 3) | (bv >> 2));
}

void PutPixel(VTFImage& img, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
    size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(img.width) + static_cast<size_t>(x)) * 4;
    img.rgba[idx + 0] = r;
    img.rgba[idx + 1] = g;
    img.rgba[idx + 2] = b;
    img.rgba[idx + 3] = a;
}

void DecodeDXTColorBlock(const uint8_t* p, bool dxt1, bool forceFourColor,
                         VTFImage& img, int bx, int by) {
    uint16_t c0 = Rd16(p);
    uint16_t c1 = Rd16(p + 2);
    uint8_t palette[4][4];

    DecodeRGB565(c0, palette[0][0], palette[0][1], palette[0][2]);
    palette[0][3] = 255;
    DecodeRGB565(c1, palette[1][0], palette[1][1], palette[1][2]);
    palette[1][3] = 255;

    bool fourColor = forceFourColor || !dxt1 || c0 > c1;
    if (fourColor) {
        for (int i = 0; i < 3; ++i) {
            palette[2][i] = static_cast<uint8_t>((2 * palette[0][i] + palette[1][i]) / 3);
            palette[3][i] = static_cast<uint8_t>((palette[0][i] + 2 * palette[1][i]) / 3);
        }
        palette[2][3] = 255;
        palette[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) {
            palette[2][i] = static_cast<uint8_t>((palette[0][i] + palette[1][i]) / 2);
        }
        palette[2][3] = 255;
        palette[3][0] = palette[3][1] = palette[3][2] = 0;
        palette[3][3] = 0;
    }

    uint32_t bits = Rd32(p + 4);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            int idx = (bits >> (2 * (4 * y + x))) & 3;
            PutPixel(img, bx + x, by + y,
                     palette[idx][0], palette[idx][1], palette[idx][2], palette[idx][3]);
        }
    }
}

void DecodeDXT1(const uint8_t* src, int srcLen, VTFImage& img) {
    int bw = Div4Up(img.width), bh = Div4Up(img.height);
    const uint8_t* p = src;
    const uint8_t* end = src + srcLen;
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            if (p + 8 > end) return;
            DecodeDXTColorBlock(p, true, false, img, bx * 4, by * 4);
            p += 8;
        }
    }
}

void DecodeDXT3(const uint8_t* src, int srcLen, VTFImage& img) {
    int bw = Div4Up(img.width), bh = Div4Up(img.height);
    const uint8_t* p = src;
    const uint8_t* end = src + srcLen;
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            if (p + 16 > end) return;
            DecodeDXTColorBlock(p + 8, false, true, img, bx * 4, by * 4);
            // Explicit 4-bit alpha: apply after colour decode
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    int bitIdx = 4 * (4 * y + x);
                    int a4 = (p[bitIdx / 8] >> (bitIdx % 8)) & 0xF;
                    uint8_t a = static_cast<uint8_t>(a4 * 17);
                    int px = bx * 4 + x, py = by * 4 + y;
                    if (px < img.width && py < img.height) {
                        size_t idx = (static_cast<size_t>(py) * img.width + px) * 4;
                        img.rgba[idx + 3] = a;
                    }
                }
            }
            p += 16;
        }
    }
}

void DecodeDXT5(const uint8_t* src, int srcLen, VTFImage& img) {
    int bw = Div4Up(img.width), bh = Div4Up(img.height);
    const uint8_t* p = src;
    const uint8_t* end = src + srcLen;
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            if (p + 16 > end) return;
            uint8_t a[8];
            a[0] = p[0];
            a[1] = p[1];
            if (a[0] > a[1]) {
                for (int i = 2; i < 8; ++i) {
                    a[i] = static_cast<uint8_t>(((8 - i) * a[0] + (i - 1) * a[1]) / 7);
                }
            } else {
                for (int i = 2; i < 6; ++i) {
                    a[i] = static_cast<uint8_t>(((6 - i) * a[0] + (i - 1) * a[1]) / 5);
                }
                a[6] = 0;
                a[7] = 255;
            }
            uint64_t alphaBits = 0;
            for (int i = 0; i < 6; ++i) alphaBits |= static_cast<uint64_t>(p[2 + i]) << (8 * i);

            DecodeDXTColorBlock(p + 8, false, true, img, bx * 4, by * 4);

            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    int idx = static_cast<int>((alphaBits >> (3 * (4 * y + x))) & 7);
                    int px = bx * 4 + x, py = by * 4 + y;
                    if (px < img.width && py < img.height) {
                        size_t pi = (static_cast<size_t>(py) * img.width + px) * 4;
                        img.rgba[pi + 3] = a[idx];
                    }
                }
            }
            p += 16;
        }
    }
}

void DecodeUncompressed(const uint8_t* src, int srcLen, uint32_t fmt, VTFImage& img) {
    int n = img.width * img.height;
    switch (fmt) {
        case FMT_RGBA8888:
            if (srcLen < n * 4) return;
            std::memcpy(img.rgba.data(), src, static_cast<size_t>(n) * 4);
            return;
        case FMT_ABGR8888:
            if (srcLen < n * 4) return;
            for (int i = 0; i < n; ++i) {
                img.rgba[i * 4 + 0] = src[i * 4 + 3];
                img.rgba[i * 4 + 1] = src[i * 4 + 2];
                img.rgba[i * 4 + 2] = src[i * 4 + 1];
                img.rgba[i * 4 + 3] = src[i * 4 + 0];
            }
            return;
        case FMT_BGRA8888:
        case FMT_BGRX8888:
            if (srcLen < n * 4) return;
            for (int i = 0; i < n; ++i) {
                img.rgba[i * 4 + 0] = src[i * 4 + 2];
                img.rgba[i * 4 + 1] = src[i * 4 + 1];
                img.rgba[i * 4 + 2] = src[i * 4 + 0];
                img.rgba[i * 4 + 3] = (fmt == FMT_BGRX8888) ? 255 : src[i * 4 + 3];
            }
            return;
        case FMT_ARGB8888:
            if (srcLen < n * 4) return;
            for (int i = 0; i < n; ++i) {
                img.rgba[i * 4 + 0] = src[i * 4 + 1];
                img.rgba[i * 4 + 1] = src[i * 4 + 2];
                img.rgba[i * 4 + 2] = src[i * 4 + 3];
                img.rgba[i * 4 + 3] = src[i * 4 + 0];
            }
            return;
        case FMT_RGB888:
            if (srcLen < n * 3) return;
            for (int i = 0; i < n; ++i) {
                img.rgba[i * 4 + 0] = src[i * 3 + 0];
                img.rgba[i * 4 + 1] = src[i * 3 + 1];
                img.rgba[i * 4 + 2] = src[i * 3 + 2];
                img.rgba[i * 4 + 3] = 255;
            }
            return;
        case FMT_BGR888:
            if (srcLen < n * 3) return;
            for (int i = 0; i < n; ++i) {
                img.rgba[i * 4 + 0] = src[i * 3 + 2];
                img.rgba[i * 4 + 1] = src[i * 3 + 1];
                img.rgba[i * 4 + 2] = src[i * 3 + 0];
                img.rgba[i * 4 + 3] = 255;
            }
            return;
        case FMT_I8:
            if (srcLen < n) return;
            for (int i = 0; i < n; ++i) {
                uint8_t v = src[i];
                img.rgba[i * 4 + 0] = v;
                img.rgba[i * 4 + 1] = v;
                img.rgba[i * 4 + 2] = v;
                img.rgba[i * 4 + 3] = 255;
            }
            return;
        case FMT_A8:
            if (srcLen < n) return;
            for (int i = 0; i < n; ++i) {
                img.rgba[i * 4 + 0] = 255;
                img.rgba[i * 4 + 1] = 255;
                img.rgba[i * 4 + 2] = 255;
                img.rgba[i * 4 + 3] = src[i];
            }
            return;
        case FMT_RGB565:
        case FMT_BGR565:
            if (srcLen < n * 2) return;
            for (int i = 0; i < n; ++i) {
                uint16_t c = Rd16(src + i * 2);
                uint8_t r, g, b;
                if (fmt == FMT_BGR565) {
                    int bv = (c >> 11) & 0x1F, gv = (c >> 5) & 0x3F, rv = c & 0x1F;
                    r = static_cast<uint8_t>((rv << 3) | (rv >> 2));
                    g = static_cast<uint8_t>((gv << 2) | (gv >> 4));
                    b = static_cast<uint8_t>((bv << 3) | (bv >> 2));
                } else {
                    DecodeRGB565(c, r, g, b);
                }
                img.rgba[i * 4 + 0] = r;
                img.rgba[i * 4 + 1] = g;
                img.rgba[i * 4 + 2] = b;
                img.rgba[i * 4 + 3] = 255;
            }
            return;
        case FMT_BGRA4444:
            if (srcLen < n * 2) return;
            for (int i = 0; i < n; ++i) {
                uint16_t c = Rd16(src + i * 2);
                uint8_t b = (c & 0xF) * 17;
                uint8_t g = ((c >> 4) & 0xF) * 17;
                uint8_t r = ((c >> 8) & 0xF) * 17;
                uint8_t a = ((c >> 12) & 0xF) * 17;
                img.rgba[i * 4 + 0] = r;
                img.rgba[i * 4 + 1] = g;
                img.rgba[i * 4 + 2] = b;
                img.rgba[i * 4 + 3] = a;
            }
            return;
        case FMT_BGRA5551:
            if (srcLen < n * 2) return;
            for (int i = 0; i < n; ++i) {
                uint16_t c = Rd16(src + i * 2);
                int bv = c & 0x1F, gv = (c >> 5) & 0x1F, rv = (c >> 10) & 0x1F;
                img.rgba[i * 4 + 0] = static_cast<uint8_t>((rv << 3) | (rv >> 2));
                img.rgba[i * 4 + 1] = static_cast<uint8_t>((gv << 3) | (gv >> 2));
                img.rgba[i * 4 + 2] = static_cast<uint8_t>((bv << 3) | (bv >> 2));
                img.rgba[i * 4 + 3] = (c & 0x8000) ? 255 : 0;
            }
            return;
        default:
            return;
    }
}

}  // namespace

VTFImage DecodeVTF(const std::vector<unsigned char>& data) {
    VTFImage img;
    if (data.size() < 80) return img;
    if (std::memcmp(data.data(), "VTF\0", 4) != 0) return img;

    const uint8_t* d = data.data();
    uint32_t verMajor = Rd32(d + 4);
    uint32_t verMinor = Rd32(d + 8);
    if (verMajor != 7) return img;

    uint32_t headerSize = Rd32(d + 12);
    int width = Rd16(d + 16);
    int height = Rd16(d + 18);
    uint32_t flags = Rd32(d + 20);
    uint16_t frames = Rd16(d + 24);
    if (frames == 0) frames = 1;
    uint32_t format = Rd32(d + 52);
    uint8_t mipCount = d[56];
    if (mipCount == 0) mipCount = 1;
    uint8_t lowResW = d[61];
    uint8_t lowResH = d[62];
    uint16_t depth = static_cast<uint16_t>(Rd16(d + 63));
    if (depth == 0) depth = 1;

    if (width <= 0 || height <= 0 || width > 8192 || height > 8192) return img;
    if (MipSize(width, height, format) <= 0) return img;

    uint64_t imageOffset = 0;

    if (verMinor >= 3) {
        // VTF 7.3+ stores a resource dictionary after the header
        uint32_t resourceCount = Rd32(d + 68);
        if (80 + static_cast<uint64_t>(resourceCount) * 8 > data.size()) return img;
        for (uint32_t i = 0; i < resourceCount; ++i) {
            const uint8_t* e = d + 80 + i * 8;
            uint32_t typeAndFlags = Rd32(e);
            uint32_t type = typeAndFlags & 0xFFFFFFu;
            uint8_t rflags = static_cast<uint8_t>(typeAndFlags >> 24);
            uint32_t rdata = Rd32(e + 4);
            if (type == 48 && !(rflags & 2)) {  // TYPE_IMAGE_DATA, not local
                imageOffset = rdata;
            }
        }
        if (imageOffset == 0) return img;
    } else {
        // VTF <= 7.2: header, then optional low-res DXT1 thumbnail, then image data
        imageOffset = headerSize;
        if (lowResW > 0 && lowResH > 0) {
            imageOffset += static_cast<uint64_t>(Div4Up(lowResW) * Div4Up(lowResH) * 8);
        }
    }

    if (imageOffset >= data.size()) return img;

    // Total image data size across all mips/frames/faces/depth
    uint64_t totalSize = 0;
    for (int m = 0; m < mipCount; ++m) {
        int mw = std::max(1, width >> m);
        int mh = std::max(1, height >> m);
        totalSize += static_cast<uint64_t>(MipSize(mw, mh, format)) * frames * depth;
        (void)mw; (void)mh;
    }
    // faces: envmap flag bit 14
    uint32_t faces = (flags & (1u << 14)) ? 6u : 1u;
    totalSize *= faces;

    uint64_t mip0BlockSize = static_cast<uint64_t>(MipSize(width, height, format)) * frames * faces * depth;
    if (totalSize == 0 || imageOffset + totalSize > data.size()) {
        // Fall back: mip0 is at the end of the file
        if (data.size() < static_cast<uint64_t>(MipSize(width, height, format))) return img;
        imageOffset = data.size() - MipSize(width, height, format);
        totalSize = MipSize(width, height, format);
        mip0BlockSize = totalSize;
    }
    uint64_t mip0Offset = imageOffset + totalSize - mip0BlockSize;

    img.width = width;
    img.height = height;
    img.rgba.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);

    const uint8_t* src = d + mip0Offset;
    int srcLen = static_cast<int>(mip0BlockSize);
    if (mip0Offset + mip0BlockSize > data.size()) return VTFImage{};

    switch (format) {
        case FMT_DXT1:
        case FMT_DXT1_ONEBITALPHA:
            DecodeDXT1(src, srcLen, img);
            break;
        case FMT_DXT3:
            DecodeDXT3(src, srcLen, img);
            break;
        case FMT_DXT5:
            DecodeDXT5(src, srcLen, img);
            break;
        default:
            DecodeUncompressed(src, srcLen, format, img);
            break;
    }

    return img;
}
