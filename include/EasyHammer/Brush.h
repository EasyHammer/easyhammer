#pragma once

#include "EasyHammer/math/Plane.h"

#include <vector>
#include <string>
#include <cstdint>

// A convex solid brush defined by bounding planes.
// Each plane's normal points inward (into the solid); the solid is the
// intersection of all half-spaces (Evaluate(p) <= 0).
class Brush {
public:
    uint32_t id = 0;

    // Planes defining the convex volume (normals point inward)
    std::vector<Plane> planes;

    // Texture name applied to each face (one per plane)
    std::vector<std::string> faceTextures;

    Brush() = default;
    explicit Brush(uint32_t brushId) : id(brushId) {}

    // Compute the AABB of the brush by intersecting all planes.
    // Returns an empty AABB if the brush is unbounded or invalid.
    AABB ComputeBounds() const;

    // Convex vertices and the ordered polygon on a particular plane.
    std::vector<glm::vec3> Vertices() const;
    std::vector<glm::vec3> FaceVertices(size_t planeIndex) const;

    // Test if a point is inside the brush (within epsilon of all planes)
    bool Contains(const glm::vec3& p, float epsilon = 0.1f) const;

    // Add a clipping plane, splitting this brush. Returns the front piece
    // (keeps the solid side) and back piece via out params.
    bool ClipByPlane(const Plane& clip, Brush& front, Brush& back) const;
};
