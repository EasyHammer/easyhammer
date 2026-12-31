#include "EasyHammer/SourceTransform.h"

#include <cmath>
#include <cstdio>

static bool nearVec(const glm::vec3& a, const glm::vec3& b, float eps = 0.001f) {
    return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps && std::abs(a.z - b.z) <= eps;
}

static bool test_vmf_angle_parse() {
    const SourceTransform::Angles parsed = SourceTransform::ParseAngles("15.5 90 -30");
    const SourceTransform::Angles missing = SourceTransform::ParseAngles("");
    bool ok = std::abs(parsed.pitch - 15.5f) < 0.001f &&
              std::abs(parsed.yaw - 90.f) < 0.001f &&
              std::abs(parsed.roll + 30.f) < 0.001f &&
              std::abs(missing.pitch) < 0.001f &&
              std::abs(missing.yaw) < 0.001f &&
              std::abs(missing.roll) < 0.001f;
    printf("  vmf_angle_parse: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_source_euler_order() {
    using namespace SourceTransform;
    // Single-axis checks for Source's Z-up right-handed convention.
    const glm::mat3 yaw90 = glm::mat3(AnglesToMatrix(Angles{ 0.f, 90.f, 0.f }));
    const glm::mat3 pitch90 = glm::mat3(AnglesToMatrix(Angles{ 90.f, 0.f, 0.f }));
    const glm::mat3 roll90 = glm::mat3(AnglesToMatrix(Angles{ 0.f, 0.f, 90.f }));
    bool ok = nearVec(yaw90 * glm::vec3(1, 0, 0), glm::vec3(0, 1, 0)) &&
              nearVec(pitch90 * glm::vec3(1, 0, 0), glm::vec3(0, 0, -1)) &&
              nearVec(roll90 * glm::vec3(0, 1, 0), glm::vec3(0, 0, 1));

    // Combined rotation must be exactly Rz(yaw) * Ry(pitch) * Rx(roll),
    // not an X-Y-Z or Z-X-Y order.
    const Angles a{ 25.f, 40.f, -15.f };
    const glm::mat4 expected = glm::rotate(glm::mat4(1.f), glm::radians(a.yaw), glm::vec3(0, 0, 1)) *
                               glm::rotate(glm::mat4(1.f), glm::radians(a.pitch), glm::vec3(0, 1, 0)) *
                               glm::rotate(glm::mat4(1.f), glm::radians(a.roll), glm::vec3(1, 0, 0));
    const glm::mat4 actual = AnglesToMatrix(a);
    for (int col = 0; col < 3; ++col)
        for (int row = 0; row < 3; ++row)
            ok = ok && std::abs(actual[col][row] - expected[col][row]) < 0.0001f;

    const glm::vec3 roundTrip = MatrixToAngles(expected);
    ok = ok && std::abs(roundTrip.x - a.pitch) < 0.01f &&
         std::abs(roundTrip.y - a.yaw) < 0.01f &&
         std::abs(roundTrip.z - a.roll) < 0.01f;
    printf("  source_euler_order: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_basis_similarity() {
    using namespace SourceTransform;
    bool ok = true;
    // The editor renders in Source's Z-up space, so its basis is identity.
    const glm::mat4 identity = SourceToRendererBasis();
    ok = ok && identity == glm::mat4(1.f);

    // Z-up yaw must become a Y-up yaw around the renderer's +Y axis.
    const glm::mat4 yUp = SourceZUpToYUpBasis();
    const glm::mat4 sourceYaw = AnglesToMatrix(Angles{ 0.f, 90.f, 0.f });
    const glm::mat4 rendererYaw = BasisSimilarity(sourceYaw, yUp);
    const glm::vec3 forward = glm::vec3(rendererYaw * glm::vec4(1, 0, 0, 1));
    // Source's -Y maps to renderer +Z? Check via the basis itself:
    const glm::vec3 expected = glm::vec3(yUp * glm::vec4(glm::vec3(sourceYaw * glm::vec4(1, 0, 0, 1)), 1.f));
    ok = ok && nearVec(forward, expected);

    // Up axis maps to +Y in Y-up, and rotation angle/magnitude is preserved.
    const glm::vec3 up = glm::vec3(yUp * glm::vec4(0, 0, 1, 1));
    ok = ok && nearVec(up, glm::vec3(0, 1, 0));
    ok = ok && nearVec(glm::vec3(rendererYaw * glm::vec4(0, 1, 0, 1)), glm::vec3(0, 1, 0));

    // Basis similarity must preserve orthonormality and determinant (+1).
    const glm::mat3 r(rendererYaw);
    ok = ok && std::abs(glm::determinant(r) - 1.f) < 0.001f;
    ok = ok && nearVec(r * glm::transpose(r) * glm::vec3(1, 0, 0), glm::vec3(1, 0, 0));

    printf("  basis_similarity: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_model_forward_axis() {
    using namespace SourceTransform;
    bool ok = true;
    const glm::vec3 origin(128.f, -64.f, 32.f);

    // Standard Portal 2 .mdl (+X forward) at angles 0 0 0 points along +X,
    // matching Source's entity angle convention; no extra offset is applied.
    const glm::mat4 standard = EntityWorldTransform(origin, Angles{ 0.f, 0.f, 0.f });
    ok = ok && nearVec(glm::vec3(standard * glm::vec4(1, 0, 0, 1)), origin + glm::vec3(1, 0, 0));
    ok = ok && nearVec(glm::vec3(standard * glm::vec4(0, 0, 1, 1)), origin + glm::vec3(0, 0, 1));

    // A +Y-forward model is rotated -90 degrees about Z before entity angles,
    // so its forward axis lands on Source's +X forward axis.
    const glm::mat4 yForward = EntityWorldTransform(origin, Angles{ 0.f, 0.f, 0.f }, glm::vec3(0.f, 1.f, 0.f));
    ok = ok && nearVec(glm::vec3(yForward * glm::vec4(0, 1, 0, 1)), origin + glm::vec3(1, 0, 0));

    // Model correction is applied in model space, before entity yaw: a +Y
    // model at yaw 90 faces +Y in world space, just like a +X model.
    const glm::mat4 yForwardYaw = EntityWorldTransform(origin, Angles{ 0.f, 90.f, 0.f }, glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 standardYaw = EntityWorldTransform(origin, Angles{ 0.f, 90.f, 0.f });
    ok = ok && nearVec(glm::vec3(yForwardYaw * glm::vec4(0, 1, 0, 1)), origin + glm::vec3(0, 1, 0));
    ok = ok && nearVec(glm::vec3(standardYaw * glm::vec4(1, 0, 0, 1)), origin + glm::vec3(0, 1, 0));

    printf("  model_forward_axis: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
