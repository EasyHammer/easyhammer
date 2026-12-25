#include "EasyHammer/VMF.h"
#include "EasyHammer/Brush.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

static bool test_keyvalues_parse() {
    std::string text =
        "\"mapversion\" \"100\"\n"
        "\"world\" {\n"
        "    \"id\" \"1\"\n"
        "    \"solid\" {\n"
        "        \"id\" \"1\"\n"
        "        \"side\" {\n"
        "            \"plane\" \"(0 0 64) (64 0 64) (64 64 64)\"\n"
        "            \"material\" \"tools/toolstrigger\"\n"
        "        }\n"
        "    }\n"
        "    \"entity\" {\n"
        "        \"classname\" \"worldspawn\"\n"
        "    }\n"
        "}\n";
    try {
        KVDocument doc = ParseKeyValues(text);
        bool ok = false;

        // Find "world" at root level
        for (const auto& elem : doc.root) {
            if (elem.key == "world") {
                ok = true;
                // Check solid inside world
                for (const auto* solid : FindChildren(elem, "solid")) {
                    for (const auto* side : FindChildren(*solid, "side")) {
                        bool hasPlane = false, hasMat = false;
                        for (const auto& c : side->children) {
                            if (c.key == "plane") hasPlane = true;
                            if (c.key == "material" && c.value == "tools/toolstrigger") hasMat = true;
                        }
                        ok = ok && hasPlane && hasMat;
                    }
                }
                break;
            }
        }
        printf("  keyvalues_parse: %s\n", ok ? "PASS" : "FAIL");
        return ok;
    } catch (const std::exception& e) {
        printf("  keyvalues_parse: FAIL (exception: %s)\n", e.what());
        return false;
    }
}

static bool test_keyvalues_write() {
    KVDocument doc;
    KVElement root("root", "");
    KVElement child("child", "value");
    child.children.emplace_back("nested", "inner");
    root.children.push_back(std::move(child));
    doc.root.push_back(std::move(root));

    std::string out = WriteKeyValues(doc);
    bool ok = out.find("\"root\"") != std::string::npos &&
              out.find("\"nested\" \"inner\"") != std::string::npos;
    printf("  keyvalues_write: %s\n", ok ? "PASS" : "FAIL");
    if (!ok) printf("    output:\n%s\n", out.c_str());
    return ok;
}

static bool test_vmf_roundtrip() {
    // Build a minimal VMF document manually
    KVDocument doc;
    KVElement world("world", "");
    world.children.emplace_back("mapversion", "100");
    world.children.emplace_back("worldlight", "0");

    KVElement solid("solid", "");
    solid.children.emplace_back("id", "1");

    KVElement side("side", "(0 0 64) (64 0 64) (64 64 64)");
    side.children.emplace_back("id", "0");
    side.children.emplace_back("plane", "(0 0 64) (64 0 64) (64 64 64)");
    side.children.emplace_back("material", "tools/toolstrigger");
    side.children.emplace_back("uaxis", "[1 0 0 0]");
    side.children.emplace_back("vaxis", "[0 1 0 0]");
    side.children.emplace_back("rotation", "0");
    side.children.emplace_back("lightmapscale", "16");
    side.children.emplace_back("smoothing", "0");
    solid.children.push_back(std::move(side));

    world.children.push_back(std::move(solid));
    doc.root.push_back(std::move(world));

    // Save to temp file
    std::filesystem::path tmpPath = std::filesystem::temp_directory_path() / "eh_test.vmf";
    if (!::SaveVMF(tmpPath, doc)) {
        printf("  vmf_roundtrip: FAIL (save)\n");
        return false;
    }

    // Load back
    KVDocument doc2;
    if (!::LoadVMF(tmpPath, doc2)) {
        printf("  vmf_roundtrip: FAIL (load)\n");
        std::filesystem::remove(tmpPath);
        return false;
    }

    // Verify structure survived round-trip
    bool ok = false;
    for (const auto& elem : doc2.root) {
        if (elem.key == "world") {
            ok = true;
            for (const auto& solid : FindChildren(elem, "solid")) {
                for (const auto* side : FindChildren(*solid, "side")) {
                    bool hasMat = false;
                    for (const auto& c : side->children) {
                        if (c.key == "material" && c.value == "tools/toolstrigger") {
                            hasMat = true;
                            break;
                        }
                    }
                    ok = ok && hasMat;
                }
            }
        }
    }

    std::filesystem::remove(tmpPath);
    printf("  vmf_roundtrip: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
