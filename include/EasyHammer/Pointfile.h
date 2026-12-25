#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>
#include <filesystem>

// A single leak path (pointfile segment): a series of connected 3D points.
// The engine writes these to a .lin file when vbsp detects a leak.
struct LeakPath {
    std::string name;          // e.g. "leak 1"
    std::vector<glm::vec3> points;  // connected vertices
};

// Parsed .lin pointfile: one or more leak paths showing where the map leaks.
struct Pointfile {
    std::vector<LeakPath> paths;

    bool empty() const { return paths.empty(); }
    size_t totalPoints() const {
        size_t n = 0;
        for (const auto& p : paths) n += p.points.size();
        return n;
    }
};

// Read a Valve .lin pointfile.
// Format: each non-empty line is "x y z". Blank lines separate paths.
// Returns empty pointfile on failure (does not throw).
Pointfile ReadPointfile(const std::filesystem::path& path);
