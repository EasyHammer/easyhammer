#include "EasyHammer/math/Plane.h"
#include "EasyHammer/Brush.h"

#include <cstdio>
#include <cmath>

static bool test_plane_from_points() {
    // Plane through (0,0,0), (1,0,0), (0,1,0) => normal (0,0,1), dist 0
    Plane p = Plane::FromPoints(
        glm::vec3(0.f, 0.f, 0.f),
        glm::vec3(1.f, 0.f, 0.f),
        glm::vec3(0.f, 1.f, 0.f));
    bool ok = glm::all(glm::epsilonEqual(p.normal, glm::vec3(0.f, 0.f, 1.f), 0.001f)) &&
              std::abs(p.dist - 0.f) < 0.001f;
    printf("  plane_from_points: %s (normal=%.2f,%.2f,%.2f dist=%.3f)\n",
           ok ? "PASS" : "FAIL", p.normal.x, p.normal.y, p.normal.z, p.dist);
    return ok;
}

static bool test_plane_evaluate() {
    Plane p = Plane::FromPoints(
        glm::vec3(0.f, 0.f, 0.f),
        glm::vec3(1.f, 0.f, 0.f),
        glm::vec3(0.f, 1.f, 0.f));
    // Point on plane => evaluate ~0
    float on = p.Evaluate(glm::vec3(0.5f, 0.5f, 0.f));
    // Point above plane (positive Z) => evaluate > 0
    float above = p.Evaluate(glm::vec3(0.5f, 0.5f, 1.f));
    // Point below plane => evaluate < 0
    float below = p.Evaluate(glm::vec3(0.5f, 0.5f, -1.f));
    bool ok = std::abs(on) < 0.001f && above > 0.f && below < 0.f;
    printf("  plane_evaluate: %s (on=%.3f above=%.3f below=%.3f)\n",
           ok ? "PASS" : "FAIL", on, above, below);
    return ok;
}

static bool test_plane_flip() {
    Plane p = Plane::FromPoints(
        glm::vec3(0.f, 0.f, 0.f),
        glm::vec3(1.f, 0.f, 0.f),
        glm::vec3(0.f, 1.f, 0.f));
    glm::vec3 nOrig = p.normal;
    float dOrig = p.dist;
    p.Flip();
    bool ok = glm::all(glm::epsilonEqual(p.normal, -nOrig, 0.001f)) &&
              std::abs(p.dist - (-dOrig)) < 0.001f;
    printf("  plane_flip: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_aabb_intersects_plane() {
    AABB box;
    box.min = glm::vec3(-1.f, -1.f, -1.f);
    box.max = glm::vec3(1.f, 1.f, 1.f);

    // Plane z = 0 cuts through the box
    Plane pz0(glm::vec3(0.f, 0.f, 1.f), 0.f);
    bool hit = box.IntersectsPlane(pz0);

    // Plane z = 2 is above the box
    Plane pz2(glm::vec3(0.f, 0.f, 1.f), 2.f);
    bool miss = !box.IntersectsPlane(pz2);

    // Plane x = -2 is outside the box
    Plane pxm2(glm::vec3(1.f, 0.f, 0.f), -2.f);
    bool miss2 = !box.IntersectsPlane(pxm2);

    bool ok = hit && miss && miss2;
    printf("  aabb_intersects_plane: %s (hit=%d miss=%d miss2=%d)\n",
           ok ? "PASS" : "FAIL", hit, miss, miss2);
    return ok;
}

static bool test_brush_contains() {
    // Create an AABB brush from -64 to +64 on all axes
    Brush brush(1);
    brush.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), 64.f));   // x >= -64
    brush.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f), 64.f));    // x <= 64
    brush.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), 64.f));   // y >= -64
    brush.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f), 64.f));    // y <= 64
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), 64.f));   // z >= -64
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f), 64.f));    // z <= 64

    bool inside = brush.Contains(glm::vec3(0.f, 0.f, 0.f));
    bool edge = brush.Contains(glm::vec3(64.f, 0.f, 0.f), 0.1f);
    bool outside = !brush.Contains(glm::vec3(100.f, 0.f, 0.f));

    bool ok = inside && edge && outside;
    printf("  brush_contains: %s (inside=%d edge=%d outside=%d)\n",
           ok ? "PASS" : "FAIL", inside, edge, outside);
    return ok;
}

static bool test_brush_compute_bounds() {
    // Brush: -64..+64 on all axes
    Brush brush(1);
    brush.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), 64.f));
    brush.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f), 64.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), 64.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f), 64.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), 64.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f), 64.f));

    AABB box = brush.ComputeBounds();
    bool ok = !box.IsEmpty() &&
              glm::all(glm::epsilonEqual(box.min, glm::vec3(-64.f), 0.1f)) &&
              glm::all(glm::epsilonEqual(box.max, glm::vec3(64.f), 0.1f));
    printf("  brush_compute_bounds: %s (min=%.1f,%.1f,%.1f max=%.1f,%.1f,%.1f)\n",
           ok ? "PASS" : "FAIL",
           box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z);
    return ok;
}

static bool test_brush_compute_bounds_empty() {
    // No planes => empty bounds
    Brush brush(1);
    AABB box = brush.ComputeBounds();
    bool ok = box.IsEmpty();
    printf("  brush_compute_bounds_empty: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_brush_clip_by_plane() {
    // Brush: 0..128 on all axes
    Brush brush(1);
    brush.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), 0.f));
    brush.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f), 128.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), 0.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f), 128.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), 0.f));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f), 128.f));

    Brush front, back;
    bool ok = brush.ClipByPlane(Plane(glm::vec3(1.f, 0.f, 0.f), 64.f), front, back);

    // Front should keep x <= 64 (bounds 0..64), back should keep x >= 64 (bounds 64..128)
    bool frontOk = !front.planes.empty() && front.planes.size() == 7;
    bool backOk = !back.planes.empty() && back.planes.size() == 7;
    printf("  brush_clip_by_plane: %s (front=%zu planes back=%zu planes)\n",
           (ok && frontOk && backOk) ? "PASS" : "FAIL",
           front.planes.size(), back.planes.size());
    return ok && frontOk && backOk;
}
