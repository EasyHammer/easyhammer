// Compatibility stubs for sourcepp crypto functions that depend on
// libtomcrypt APIs not present in the system version (1.18.2).
// Only CRC32 and Adler32 are compiled from sourcepp; everything else is stubbed.
// Sufficient for basic (unsigned, unencrypted) VPK mounting.
// Also implements miniz VPK decompression functions using system zlib (Linux only).
#include <sourcepp/crypto/SHA256.h>
#include <sourcepp/crypto/RSA.h>
#include <sourcepp/crypto/MD5.h>
#include <sourcepp/crypto/AES.h>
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

#ifndef _WIN32
// miniz wrappers using system zlib (VPK.cpp needs these for decompression)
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
#endif // _WIN32

} // namespace sourcepp::crypto
