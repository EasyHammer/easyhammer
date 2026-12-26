#include "EasyHammer/Brush.h"

#include <glm/glm.hpp>
#include <limits>
#include <algorithm>
#include <cmath>

std::vector<glm::vec3> Brush::Vertices() const {
    std::vector<glm::vec3> points;
    for (size_t i = 0; i < planes.size(); ++i) {
        for (size_t j = i + 1; j < planes.size(); ++j) {
            for (size_t k = j + 1; k < planes.size(); ++k) {
                const auto& a = planes[i];
                const auto& b = planes[j];
                const auto& c = planes[k];
                float determinant = glm::dot(a.normal, glm::cross(b.normal, c.normal));
                if (std::abs(determinant) < 1e-6f) continue;
                glm::vec3 p = (a.dist * glm::cross(b.normal, c.normal) +
                    b.dist * glm::cross(c.normal, a.normal) +
                    c.dist * glm::cross(a.normal, b.normal)) / determinant;
                if (!Contains(p, 0.1f)) continue;
                bool duplicate = false;
                for (const auto& q : points) if (glm::length(p - q) < 0.05f) { duplicate = true; break; }
                if (!duplicate) points.push_back(p);
            }
        }
    }
    return points;
}

AABB Brush::ComputeBounds() const {
    AABB box;
    for (const auto& p : Vertices()) box.AddPoint(p);
    return box;
}

std::vector<glm::vec3> Brush::FaceVertices(size_t planeIndex) const {
    std::vector<glm::vec3> face;
    if (planeIndex >= planes.size()) return face;
    const auto& plane = planes[planeIndex];
    glm::vec3 center(0.f);
    for (const auto& p : Vertices()) {
        if (std::abs(plane.Evaluate(p)) <= 0.1f) { face.push_back(p); center += p; }
    }
    if (face.size() < 3) return {};
    center /= static_cast<float>(face.size());
    glm::vec3 ref = std::abs(plane.normal.z) > 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
    glm::vec3 u = glm::normalize(glm::cross(plane.normal, ref));
    glm::vec3 v = glm::cross(plane.normal, u);
    std::sort(face.begin(), face.end(), [&](const glm::vec3& a, const glm::vec3& b) {
        return std::atan2(glm::dot(a - center, v), glm::dot(a - center, u)) <
               std::atan2(glm::dot(b - center, v), glm::dot(b - center, u));
    });
    return face;
}
bool Brush::Contains(const glm::vec3& p, float epsilon) const {
    for (const auto& pl : planes) {
        if (pl.Evaluate(p) > epsilon) return false;
    }
    return true;
}

bool Brush::ClipByPlane(const Plane& clip, Brush& front, Brush& back) const {
    // Split the convex brush by the clip plane.
    // front = solid side (clip.Evaluate <= 0), back = other side.
    // Simplified implementation: reconstruct planes with clipping.
    // This is a placeholder; full CSG splitting is implemented incrementally.

    front = *this;
    back = *this;

    // Add clip plane to front (inward normal = clip normal, solid on negative side)
    front.planes.push_back(clip);
    front.faceTextures.push_back("clip");

    // Add flipped clip plane to back
    Plane flipped = clip;
    flipped.Flip();
    back.planes.push_back(flipped);
    back.faceTextures.push_back("clip");

    return true;
}
