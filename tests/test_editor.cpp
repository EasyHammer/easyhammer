#include "EasyHammer/EntityIO.h"
#include "EasyHammer/Brush.h"
#include <cmath>

static bool test_connection_roundtrip() {
    IOLink link;
    link.srcOutput = "OnPressed";
    link.dstInput = "Open";
    link.parameter = "value,with,commas";
    link.delay = 1.25f;
    link.timesToFire = 2;
    IOLink decoded;
    bool ok = DecodeConnection(EncodeConnection(link, "door1"), decoded) &&
        decoded.externalTarget == "door1" && decoded.dstInput == "Open" &&
        decoded.parameter == link.parameter && std::abs(decoded.delay - link.delay) < 0.001f &&
        decoded.timesToFire == 2 && !DecodeConnection("invalid", decoded);
    printf("  connection_roundtrip: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_rotated_brush() {
    Brush brush(1);
    glm::vec3 x = glm::normalize(glm::vec3(1, 1, 0));
    glm::vec3 y = glm::normalize(glm::vec3(-1, 1, 0));
    glm::vec3 z(0, 0, 1);
    for (auto axis : {x, y, z}) {
        brush.planes.emplace_back(axis, 32.f);
        brush.planes.emplace_back(-axis, 32.f);
    }
    auto points = brush.Vertices();
    auto bounds = brush.ComputeBounds();
    bool ok = points.size() == 8 && !bounds.IsEmpty() &&
        std::abs(bounds.max.x - 32.f * std::sqrt(2.f)) < 0.01f;
    for (size_t i = 0; i < brush.planes.size(); ++i) ok = ok && brush.FaceVertices(i).size() == 4;
    printf("  rotated_brush: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
