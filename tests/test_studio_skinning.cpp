#include "EasyHammer/StudioSkinning.h"
#include <cmath>
#include <glm/gtc/constants.hpp>

static bool near(float a, float b, float epsilon = 0.001f) {
    return std::abs(a - b) <= epsilon;
}

static bool test_studio_bind_pose_skinning() {
    std::vector<int> parents{ -1, 0 };
    std::vector<glm::vec3> positions{ glm::vec3(0.f), glm::vec3(10.f, 0.f, 0.f) };
    std::vector<glm::vec4> rotations{ glm::vec4(0.f, 0.f, 0.f, 1.f), glm::vec4(0.f, 0.f, 0.f, 1.f) };
    std::vector<glm::mat4> poseToBone{ glm::mat4(1.f), glm::translate(glm::mat4(1.f), glm::vec3(-10.f, 0.f, 0.f)) };
    const auto palette = StudioSkinning::BuildSkinMatrices(parents, poseToBone, positions, rotations);
    const std::array<float, 3> weights{ 1.f, 0.f, 0.f };
    const std::array<int8_t, 3> bones{ 1, -1, -1 };
    const glm::vec3 input(12.f, 0.f, 0.f);
    const glm::vec3 output = StudioSkinning::SkinPosition(input, weights, bones, palette);
    bool ok = palette.size() == 2 && near(output.x, 12.f) && near(output.y, 0.f) && near(output.z, 0.f);
    printf("  studio_bind_pose_skinning: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_studio_animated_pose_skinning() {
    std::vector<int> parents{ -1, 0 };
    std::vector<glm::vec3> positions{ glm::vec3(0.f), glm::vec3(10.f, 0.f, 0.f) };
    const glm::quat turn = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.f, 0.f, 1.f));
    std::vector<glm::vec4> rotations{ glm::vec4(0.f, 0.f, 0.f, 1.f), glm::vec4(turn.x, turn.y, turn.z, turn.w) };
    std::vector<glm::mat4> poseToBone{ glm::mat4(1.f), glm::translate(glm::mat4(1.f), glm::vec3(-10.f, 0.f, 0.f)) };
    const auto palette = StudioSkinning::BuildSkinMatrices(parents, poseToBone, positions, rotations);
    const std::array<float, 3> weights{ 1.f, 0.f, 0.f };
    const std::array<int8_t, 3> bones{ 1, -1, -1 };
    const glm::vec3 position = StudioSkinning::SkinPosition(glm::vec3(12.f, 0.f, 0.f), weights, bones, palette);
    const glm::vec3 normal = StudioSkinning::SkinNormal(glm::vec3(1.f, 0.f, 0.f), weights, bones, palette);
    const bool ok = palette.size() == 2 && near(position.x, 10.f) && near(position.y, 2.f) &&
        near(normal.x, 0.f) && near(normal.y, 1.f);
    printf("  studio_animated_pose_skinning: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_studio_compressed_quat64() {
    const glm::quat q = StudioSkinning::DecodeCompressedQuat64(0x4000020000161f78ULL);
    const bool ok = std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w) &&
        near(glm::length(q), 1.f) && near(q.x, 0.382683f) && near(q.y, 0.f) && near(q.z, 0.f) && near(q.w, 0.923880f);
    printf("  studio_compressed_quat64: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
