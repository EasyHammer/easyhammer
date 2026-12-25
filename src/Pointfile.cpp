#include "EasyHammer/Pointfile.h"

#include <fstream>
#include <sstream>
#include <cstring>

Pointfile ReadPointfile(const std::filesystem::path& path) {
    Pointfile pf;

    std::ifstream file(path, std::ios::binary);
    if (!file) return pf;

    std::string line;
    LeakPath current;
    bool haveCurrent = false;

    auto flushCurrent = [&]() {
        if (haveCurrent && current.points.size() >= 2) {
            pf.paths.push_back(std::move(current));
        }
        current = LeakPath();
        haveCurrent = false;
    };

    while (std::getline(file, line)) {
        // Strip trailing carriage return / whitespace
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' ||
                                 line.back() == '\t' || line.back() == '\n')) {
            line.pop_back();
        }

        // Blank line -> end of current leak path
        if (line.empty()) {
            flushCurrent();
            continue;
        }

        // Parse "x y z"
        std::istringstream iss(line);
        float x = 0.f, y = 0.f, z = 0.f;
        if (!(iss >> x >> y >> z)) {
            // Unparseable line -> treat as path separator
            flushCurrent();
            continue;
        }

        if (!haveCurrent) {
            current.name = "leak";
            haveCurrent = true;
        }
        current.points.emplace_back(x, y, z);
    }

    flushCurrent();
    return pf;
}
