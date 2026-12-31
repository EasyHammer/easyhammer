#pragma once

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <string_view>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

// Source engine / Portal 2 entity and model transform conventions.
//
// World space is Source's right-handed Z-up space (+X forward, +Y left, +Z up).
// VMF "angles" values are stored as Pitch Yaw Roll (rotation order Y Z X) and
// Source builds the orientation as Rz(yaw) * Ry(pitch) * Rx(roll), applied to
// local coordinates as roll first, then pitch, then yaw.
//
// Studio models (.mdl/VVD) are authored in model space with +X forward. When a
// renderer uses another coordinate system (for example OpenGL-style Y-up), the
// same basis change B must conjugate every rotation (B * R * B^-1) and also be
// applied to model vertices. EasyHammer renders directly in Source world space,
// so its basis is the identity; the helpers below keep that explicit and make a
// future Y-up renderer conversion correct instead of accidentally mixing axes.
namespace SourceTransform {

struct Angles {
    float pitch = 0.f;
    float yaw = 0.f;
    float roll = 0.f;
};

inline bool ParseAngles(std::string_view text, Angles& out) {
    std::string normalized(text);
    std::replace(normalized.begin(), normalized.end(), ',', ' ');
    std::istringstream stream(normalized);
    float pitch = 0.f, yaw = 0.f, roll = 0.f;
    const bool any = static_cast<bool>(stream >> pitch);
    if (any) {
        if (!(stream >> yaw)) yaw = 0.f;
        if (!(stream >> roll)) roll = 0.f;
    }
    out.pitch = pitch;
    out.yaw = yaw;
    out.roll = roll;
    return any;
}

inline Angles ParseAngles(std::string_view text) {
    Angles result;
    ParseAngles(text, result);
    return result;
}

// VMF stores pitch/yaw/roll. Source's QAngle::AngleMatrix is Rz(yaw) * Ry(pitch) * Rx(roll).
inline glm::mat4 AnglesToMatrix(const Angles& angles) {
    return glm::rotate(glm::mat4(1.f), glm::radians(angles.yaw), glm::vec3(0.f, 0.f, 1.f)) *
           glm::rotate(glm::mat4(1.f), glm::radians(angles.pitch), glm::vec3(0.f, 1.f, 0.f)) *
           glm::rotate(glm::mat4(1.f), glm::radians(angles.roll), glm::vec3(1.f, 0.f, 0.f));
}

inline glm::mat4 AnglesToMatrix(const glm::vec3& pitchYawRoll) {
    return AnglesToMatrix(Angles{ pitchYawRoll.x, pitchYawRoll.y, pitchYawRoll.z });
}

// Decompose a Source orientation matrix back into VMF pitch/yaw/roll values.
inline glm::vec3 MatrixToAngles(const glm::mat4& rotation) {
    const glm::mat3 m(rotation);
    const float pitch = std::asin(std::clamp(-m[0][2], -1.f, 1.f));
    const float cp = std::cos(pitch);
    float yaw = 0.f;
    float roll = 0.f;
    if (std::abs(cp) > 1e-5f) {
        yaw = std::atan2(m[0][1], m[0][0]);
        roll = std::atan2(m[1][2], m[2][2]);
    } else {
        yaw = std::atan2(-m[1][0], m[1][1]);
    }
    return glm::vec3(glm::degrees(pitch), glm::degrees(yaw), glm::degrees(roll));
}

// Local +X (the Source model forward axis) in Source world space.
inline glm::vec3 ForwardDirection(const Angles& angles) {
    const glm::mat4 rotation = AnglesToMatrix(angles);
    return glm::vec3(rotation * glm::vec4(1.f, 0.f, 0.f, 1.f));
}

// Rotation that takes one unit axis to another. Identity when the axes match.
inline glm::mat3 RotationFromTo(glm::vec3 from, glm::vec3 to) {
    const float fromLength = glm::length(from);
    const float toLength = glm::length(to);
    if (fromLength < 1e-6f || toLength < 1e-6f) return glm::mat3(1.f);
    from /= fromLength;
    to /= toLength;
    const float dot = std::clamp(glm::dot(from, to), -1.f, 1.f);
    if (dot > 1.f - 1e-6f) return glm::mat3(1.f);
    glm::vec3 axis = glm::cross(from, to);
    if (glm::length(axis) < 1e-6f) {
        // Opposite directions: choose any axis orthogonal to "from".
        const glm::vec3 reference = std::abs(from.x) < 0.9f ? glm::vec3(1.f, 0.f, 0.f) : glm::vec3(0.f, 1.f, 0.f);
        axis = glm::normalize(glm::cross(from, reference));
        return glm::mat3(glm::rotate(glm::mat4(1.f), glm::pi<float>(), axis));
    }
    axis = glm::normalize(axis);
    return glm::mat3(glm::rotate(glm::mat4(1.f), std::acos(dot), axis));
}

// Source world is Z-up right-handed. The editor's OpenGL viewports also use
// Source's Z-up world directly; no axis remap is applied between VMF and renderer.
inline glm::mat4 SourceToRendererBasis() {
    return glm::mat4(1.f);
}

// Proper right-handed Source Z-up -> OpenGL Y-up basis:
//   x' = x, y' = z, z' = -y
// For renderers that do convert coordinates, use BasisSimilarity() on every
// rotation and apply the same basis to model positions and normals.
inline glm::mat4 SourceZUpToYUpBasis() {
    glm::mat4 basis(1.f);
    basis[0] = glm::vec4(1.f, 0.f, 0.f, 0.f);
    basis[1] = glm::vec4(0.f, 0.f, -1.f, 0.f);
    basis[2] = glm::vec4(0.f, 1.f, 0.f, 0.f);
    basis[3] = glm::vec4(0.f, 0.f, 0.f, 1.f);
    return basis;
}

// Similarity transform: converts a rotation expressed in Source axes into the
// renderer's axes without changing handedness, scale, or rotation angle.
inline glm::mat4 BasisSimilarity(const glm::mat4& sourceRotation, const glm::mat4& sourceToRenderer) {
    return sourceToRenderer * sourceRotation * glm::inverse(sourceToRenderer);
}

// Portal 2 studio models normally face +X (some assets face +Y). Source's
// entity angles also treat +X as forward. This returns the model-space yaw
// correction needed to align a model authored on a different forward axis with
// Source's +X forward convention. It is identity for the normal +X models.
inline glm::mat4 ModelAxisCorrection(const glm::vec3& modelForward = glm::vec3(1.f, 0.f, 0.f)) {
    return glm::mat4(RotationFromTo(modelForward, glm::vec3(1.f, 0.f, 0.f)));
}

// Full source-entity/model transform in the editor's renderer space.
// - angles are VMF Pitch Yaw Roll and use Source's Rz * Ry * Rx order.
// - basis is identity for EasyHammer's Z-up renderer.
// - modelForward lets callers identify models authored +Y instead of +X.
inline glm::mat4 EntityWorldTransform(const glm::vec3& origin,
                                      const Angles& angles,
                                      const glm::vec3& modelForward = glm::vec3(1.f, 0.f, 0.f),
                                      const glm::mat4& sourceToRenderer = SourceToRendererBasis()) {
    const glm::mat4 sourceRotation = AnglesToMatrix(angles);
    const glm::mat4 rendererRotation = BasisSimilarity(sourceRotation, sourceToRenderer);
    const glm::mat4 modelCorrection = BasisSimilarity(ModelAxisCorrection(modelForward), sourceToRenderer);
    return glm::translate(glm::mat4(1.f), origin) * rendererRotation * modelCorrection;
}

inline glm::mat4 EntityWorldTransform(const glm::vec3& origin,
                                      const glm::vec3& pitchYawRoll,
                                      const glm::vec3& modelForward = glm::vec3(1.f, 0.f, 0.f),
                                      const glm::mat4& sourceToRenderer = SourceToRendererBasis()) {
    return EntityWorldTransform(origin, Angles{ pitchYawRoll.x, pitchYawRoll.y, pitchYawRoll.z },
                                modelForward, sourceToRenderer);
}

}  // namespace SourceTransform
