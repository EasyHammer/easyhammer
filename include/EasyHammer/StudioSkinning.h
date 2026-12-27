#pragma once

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace StudioSkinning {

inline glm::quat DecodeCompressedQuat64(uint64_t packed) {
    constexpr uint64_t componentMask = (uint64_t(1) << 21) - 1;
    const auto decode = [](uint64_t component) {
        constexpr double range = double((uint64_t(1) << 21) - 1) * 0.5;
        return static_cast<float>(double(component) / range - 1.0);
    };
    const float x = decode(packed & componentMask);
    const float y = decode((packed >> 21) & componentMask);
    const float z = decode((packed >> 42) & componentMask);
    float w = static_cast<float>(std::sqrt(std::max(0.0, 1.0 - double(x*x) - double(y*y) - double(z*z))));
    if ((packed >> 63) != 0) w = -w;
    glm::quat result(w, x, y, z);
    return glm::length(result) > 1e-5f ? glm::normalize(result) : glm::quat(1.f, 0.f, 0.f, 0.f);
}

inline std::vector<glm::mat4> BuildSkinMatrices(
    const std::vector<int>& parents,
    const std::vector<glm::mat4>& poseToBone,
    const std::vector<glm::vec3>& positions,
    const std::vector<glm::vec4>& rotations) {
    const size_t count = parents.size();
    if (poseToBone.size() != count || positions.size() != count || rotations.size() != count) return {};

    std::vector<glm::mat4> boneToWorld(count, glm::mat4(1.f));
    std::vector<glm::mat4> skinMatrices(count, glm::mat4(1.f));
    for (size_t i = 0; i < count; ++i) {
        const glm::vec4 rotation = rotations[i];
        glm::quat q(rotation.w, rotation.x, rotation.y, rotation.z);
        q = glm::length(q) > 1e-5f ? glm::normalize(q) : glm::quat(1.f, 0.f, 0.f, 0.f);
        const glm::mat4 local = glm::translate(glm::mat4(1.f), positions[i]) * glm::mat4_cast(q);
        const int parent = parents[i];
        boneToWorld[i] = parent >= 0 && static_cast<size_t>(parent) < i
            ? boneToWorld[static_cast<size_t>(parent)] * local : local;
        skinMatrices[i] = boneToWorld[i] * poseToBone[i];
    }
    return skinMatrices;
}

inline glm::vec3 SkinPosition(
    const glm::vec3& position,
    const std::array<float, 3>& weights,
    const std::array<int8_t, 3>& bones,
    const std::vector<glm::mat4>& skinMatrices) {
    glm::vec3 result(0.f);
    float weightSum = 0.f;
    for (size_t i = 0; i < weights.size(); ++i) {
        const int bone = bones[i];
        const float weight = weights[i];
        if (bone < 0 || static_cast<size_t>(bone) >= skinMatrices.size() || weight <= 0.f) continue;
        result += glm::vec3(skinMatrices[static_cast<size_t>(bone)] * glm::vec4(position, 1.f)) * weight;
        weightSum += weight;
    }
    return weightSum > 1e-5f ? result / weightSum : position;
}

inline glm::vec3 SkinNormal(
    const glm::vec3& normal,
    const std::array<float, 3>& weights,
    const std::array<int8_t, 3>& bones,
    const std::vector<glm::mat4>& skinMatrices) {
    glm::vec3 result(0.f);
    float weightSum = 0.f;
    for (size_t i = 0; i < weights.size(); ++i) {
        const int bone = bones[i];
        const float weight = weights[i];
        if (bone < 0 || static_cast<size_t>(bone) >= skinMatrices.size() || weight <= 0.f) continue;
        result += glm::mat3(skinMatrices[static_cast<size_t>(bone)]) * normal * weight;
        weightSum += weight;
    }
    if (weightSum <= 1e-5f) return normal;
    result /= weightSum;
    return glm::length(result) > 1e-5f ? glm::normalize(result) : normal;
}

} // namespace StudioSkinning
