#include "EasyHammer/Brush.h"

#include <glm/glm.hpp>
#include <limits>

AABB Brush::ComputeBounds() const {
    AABB box;
    if (planes.empty()) return box;

    // For each plane, the solid is on the negative side (Evaluate <= 0).
    // A bounded box is formed by the intersection of all half-spaces.
    // We compute corners by intersecting triplets of planes and keeping
    // points that satisfy all other planes.
    std::vector<glm::vec3> candidatePoints;

    // Plane-triplet intersections for candidate vertices
    for (size_t i = 0; i < planes.size(); ++i) {
        for (size_t j = i + 1; j < planes.size(); ++j) {
            for (size_t k = j + 1; k < planes.size(); ++k) {
                const Plane& p1 = planes[i];
                const Plane& p2 = planes[j];
                const Plane& p3 = planes[k];

                // Solve the 3x3 linear system: n_i · p = d_i
                glm::mat3 M(p1.normal, p2.normal, p3.normal);
                glm::vec3 dvec(p1.dist, p2.dist, p3.dist);
                float det = glm::determinant(M);
                if (std::abs(det) < 1e-6f) continue;  // parallel planes

                glm::vec3 pt = glm::inverse(M) * dvec;

                // Check point satisfies all planes (inside the solid)
                bool inside = true;
                for (const auto& p : planes) {
                    if (p.Evaluate(pt) > 0.1f) { inside = false; break; }
                }
                if (inside) candidatePoints.push_back(pt);
            }
        }
    }

    // Also intersect pairs of planes with coordinate bounds for unbounded cases
    // (kept simple: if we have candidates, build box from them)
    for (const auto& pt : candidatePoints) box.AddPoint(pt);

    return box;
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
