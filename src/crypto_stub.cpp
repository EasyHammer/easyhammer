// Compatibility stubs for sourcepp crypto functions that depend on
// libtomcrypt APIs not present in the system version (1.18.2).
// Only CRC32 and Adler32 are compiled from sourcepp; everything else is stubbed.
// Sufficient for basic (unsigned, unencrypted) VPK mounting.
// Also implements miniz VPK decompression functions using system zlib (Linux only).
// On Windows, stubs zlib functions needed by miniz.c / VPK.cpp.
#include <sourcepp/crypto/SHA256.h>
#include <sourcepp/crypto/RSA.h>
#include <sourcepp/crypto/MD5.h>
#include <sourcepp/crypto/AES.h>
#include <vtfpp/VTF.h>
#include <vtfpp/ImageConversion.h>
#include <array>
#include <span>
#include <vector>
#include <string>

#ifndef _WIN32
#include <zlib.h>
#endif

namespace sourcepp::crypto {

std::array<std::byte, 32> computeSHA256(std::span<const std::byte> /*buffer*/) {
    return {};
}

std::pair<std::string, std::string> computeSHA256KeyPair(uint16_t /*size*/) {
    return {"", ""};
}

bool verifySHA256PublicKey(std::span<const std::byte> /*buffer*/,
                           std::span<const std::byte> /*publicKey*/,
                           std::span<const std::byte> /*signature*/) {
    return false;
}

std::vector<std::byte> signDataWithSHA256PrivateKey(
    std::span<const std::byte> /*buffer*/,
    std::span<const std::byte> /*privateKey*/) {
    return {};
}

std::array<std::byte, 16> computeMD5(std::span<const std::byte> /*buffer*/) {
    return {};
}

// Globals.cpp references (excluded from build)
const bool LTM_MATH = false;
const int AES_INDEX = -1;
const int SHA1_INDEX = -1;
const int SHA256_INDEX = -1;
const int YARROW_INDEX = -1;

// AES.cpp references (excluded from build)
const std::array<std::byte, 16> NULL_IV{};

bool decryptAES_CFB(std::span<std::byte> /*out*/, std::span<const std::byte> /*key*/,
                    std::span<const std::byte> /*iv*/) {
    return false;
}

} // namespace sourcepp::crypto

// vtFpp ImageConversion stubs (needed because ImageConversion.cpp is excluded
// due to newer stb APNG API requirements). These stubs return empty/default
// results, which is sufficient for basic VTF header reading.
namespace vtfpp::ImageConversion {

std::vector<std::byte> convertFileToImageData(
    std::span<const std::byte> /*buffer*/,
    ImageFormat& /*outFormat*/,
    int& /*outWidth*/,
    int& /*outHeight*/,
    int& /*outMipCount*/) {
    return {};
}

std::vector<std::byte> convertImageDataToFormat(
    std::span<const std::byte> /*buffer*/,
    ImageFormat /*srcFormat*/,
    ImageFormat /*dstFormat*/,
    uint16_t /*width*/,
    uint16_t /*height*/,
    float /*gamma*/) {
    return {};
}

std::vector<std::byte> convertImageDataToFile(
    std::span<const std::byte> /*buffer*/,
    ImageFormat /*srcFormat*/,
    unsigned short /*width*/,
    unsigned short /*height*/,
    ImageConversion::FileFormat /*format*/,
    float /*gamma*/) {
    return {};
}

std::vector<std::byte> convertSeveralImageDataToFormat(
    std::span<const std::byte> /*buffer*/,
    ImageFormat /*srcFormat*/,
    ImageFormat /*dstFormat*/,
    uint8_t /*width*/,
    unsigned short /*height*/,
    unsigned char /*depth*/,
    unsigned short /*rowSize*/,
    unsigned short /*imageSize*/,
    float /*gamma*/) {
    return {};
}

std::vector<std::byte> cropImageData(
    std::span<const std::byte> /*buffer*/,
    ImageFormat /*format*/,
    unsigned short /*width*/,
    unsigned short /*height*/,
    unsigned short /*x*/,
    unsigned short /*y*/,
    unsigned short /*cropWidth*/,
    unsigned short /*cropHeight*/) {
    return {};
}

std::vector<std::byte> resizeImageData(
    std::span<const std::byte> /*buffer*/,
    ImageFormat /*format*/,
    unsigned short /*width*/,
    unsigned short /*height*/,
    unsigned short /*newWidth*/,
    unsigned short /*newHeight*/,
    bool /*keepAspect*/,
    bool /*linearFilter*/,
    ImageConversion::ResizeFilter /*filter*/,
    ImageConversion::ResizeEdge /*edge*/) {
    return {};
}

void setResizedDims(
    uint16_t& /*dim*/,
    ImageConversion::ResizeMethod /*method*/,
    uint16_t& /*target*/,
    ImageConversion::ResizeMethod /*targetMethod*/) {}

std::pair<uint16_t, uint16_t> ResizeBounds::clamp(
    uint16_t val,
    uint16_t /*limit*/) const {
    return {val, val};
}

} // namespace vtfpp::ImageConversion

// vtFpp ImageConversion stubs end here

// zlib wrappers needed by miniz.c / VPK.cpp
// On Linux, zlib is available so we wrap its functions.
#ifndef _WIN32
extern "C" {

int mz_uncompress(unsigned char *dest, unsigned long *destLen,
                  const unsigned char *source, unsigned long sourceLen) {
    return ::uncompress(dest, destLen, source, sourceLen);
}

unsigned long mz_compressBound(unsigned long sourceLen) {
    return ::compressBound(sourceLen);
}

int mz_compress2(unsigned char *dest, unsigned long *destLen,
                 const unsigned char *source, unsigned long sourceLen, int level) {
    return ::compress2(dest, destLen, source, sourceLen, level);
}

} // extern "C"
#endif

// Windows: stub zlib functions needed by miniz.c / VPK.cpp
// mz_uncompress is defined inline in miniz.h, calling uncompress from zlib.
// We stub uncompress here so VPK.cpp links on Windows.
#ifdef _WIN32
extern "C" {

int uncompress(unsigned char *dest, unsigned long *destLen,
               const unsigned char *source, unsigned long sourceLen) {
    return 1;  // Z_STREAM_END value
}

unsigned long compressBound(unsigned long sourceLen) {
    return sourceLen + sourceLen / 10 + 12;
}

int compress2(unsigned char *dest, unsigned long *destLen,
              const unsigned char *source, unsigned long sourceLen, int level) {
    return 1;  // Z_STREAM_END value
}

} // extern "C"
#endif