#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/epsilon.hpp>

#include <array>
#include <cmath>
#include <limits>

// A plane in 3D space: normal * point = dist
// Normal is unit-length. dist is the signed distance from origin.
struct Plane {
    glm::vec3 normal = glm::vec3(0.f, 0.f, 1.f);
    float dist = 0.f;

    Plane() = default;
    Plane(const glm::vec3& n, float d) : normal(glm::normalize(n)), dist(d) {}

    // Plane from 3 points (counter-clockwise winding => normal by right-hand rule)
    static Plane FromPoints(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        float d = glm::dot(n, a);
        return Plane(n, d);
    }

    // Signed distance from point to plane (positive = in front of plane)
    float Evaluate(const glm::vec3& p) const {
        return glm::dot(normal, p) - dist;
    }

    // Flip plane orientation
    void Flip() {
        normal = -normal;
        dist = -dist;
    }

    // Closest point on plane to given point
    glm::vec3 ClosestPoint(const glm::vec3& p) const {
        float t = Evaluate(p);
        return p - normal * t;
    }

    bool operator==(const Plane& o) const {
        const float eps = 1e-4f;
        return glm::all(glm::epsilonEqual(normal, o.normal, eps)) &&
               std::abs(dist - o.dist) < eps;
    }
};

// Axis-aligned bounding box
struct AABB {
    glm::vec3 min = glm::vec3(std::numeric_limits<float>::max());
    glm::vec3 max = glm::vec3(-std::numeric_limits<float>::max());

    bool IsEmpty() const { return min.x > max.x; }

    void AddPoint(const glm::vec3& p) {
        min = glm::min(min, p);
        max = glm::max(max, p);
    }

    void AddAABB(const AABB& o) {
        min = glm::min(min, o.min);
        max = glm::max(max, o.max);
    }

    glm::vec3 Center() const { return (min + max) * 0.5f; }
    glm::vec3 Size() const { return max - min; }

    // 8 corners of the box
    std::array<glm::vec3, 8> Corners() const {
        return {{
            {min.x, min.y, min.z}, {max.x, min.y, min.z},
            {max.x, max.y, min.z}, {min.x, max.y, min.z},
            {min.x, min.y, max.z}, {max.x, min.y, max.z},
            {max.x, max.y, max.z}, {min.x, max.y, max.z},
        }};
    }

    bool IntersectsPlane(const Plane& p) const {
        // For each axis, pick the box corner that is farthest in +normal direction
        glm::vec3 positive, negative;
        positive.x = p.normal.x >= 0.f ? max.x : min.x;
        positive.y = p.normal.y >= 0.f ? max.y : min.y;
        positive.z = p.normal.z >= 0.f ? max.z : min.z;
        negative.x = p.normal.x >= 0.f ? min.x : max.x;
        negative.y = p.normal.y >= 0.f ? min.y : max.y;
        negative.z = p.normal.z >= 0.f ? min.z : max.z;
        float dPositive = glm::dot(p.normal, positive) - p.dist;
        float dNegative = glm::dot(p.normal, negative) - p.dist;
        return dNegative <= 0.f && dPositive >= 0.f;
    }
};
