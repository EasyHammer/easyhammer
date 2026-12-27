#include "EasyHammer/VPKMount.h"
#include <chrono>
#include <fstream>

static bool test_vpk_preload_entries() {
    auto appendU16 = [](std::vector<unsigned char>& out, uint16_t value) {
        out.push_back(static_cast<unsigned char>(value));
        out.push_back(static_cast<unsigned char>(value >> 8));
    };
    auto appendU32 = [](std::vector<unsigned char>& out, uint32_t value) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<unsigned char>(value >> (i * 8)));
    };
    auto appendString = [](std::vector<unsigned char>& out, const std::string& value) {
        out.insert(out.end(), value.begin(), value.end());
        out.push_back(0);
    };

    std::vector<unsigned char> tree;
    appendString(tree, "txt");
    appendString(tree, " ");
    auto appendEntry = [&](const std::string& name, const std::string& preload, uint16_t archive, uint32_t length) {
        appendString(tree, name);
        appendU32(tree, 0); // CRC
        appendU16(tree, static_cast<uint16_t>(preload.size()));
        appendU16(tree, archive);
        appendU32(tree, 0); // archive offset
        appendU32(tree, length);
        appendU16(tree, 0xffff);
        tree.insert(tree.end(), preload.begin(), preload.end());
    };
    appendEntry("preload", "abc", 0x7fff, 0);
    appendEntry("mixed", "ab", 0, 3);
    appendString(tree, ""); // end names
    appendString(tree, ""); // end paths
    appendString(tree, ""); // end extensions

    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto base = std::filesystem::temp_directory_path() /
        ("easyhammer_vpk_preload_" + std::to_string(unique));
    const auto directoryVpk = std::filesystem::path(base.string() + "_dir.vpk");
    const auto archiveVpk = std::filesystem::path(base.string() + "_000.vpk");
    bool ok = false;
    {
        std::vector<unsigned char> bytes;
        appendU32(bytes, 0x55aa1234);
        appendU32(bytes, 1);
        appendU32(bytes, static_cast<uint32_t>(tree.size()));
        bytes.insert(bytes.end(), tree.begin(), tree.end());
        std::ofstream file(directoryVpk, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    {
        std::ofstream file(archiveVpk, std::ios::binary);
        file.write("cde", 3);
    }

    VPKMount mount;
    if (mount.Open(directoryVpk)) {
        const auto preload = mount.ReadEntry("preload.txt");
        const auto mixed = mount.ReadEntry("mixed.txt");
        ok = preload && mixed && std::string(preload->begin(), preload->end()) == "abc" &&
            std::string(mixed->begin(), mixed->end()) == "abcde";
    }
    std::error_code ignored;
    std::filesystem::remove(directoryVpk, ignored);
    std::filesystem::remove(archiveVpk, ignored);
    printf("  vpk_preload_entries: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
