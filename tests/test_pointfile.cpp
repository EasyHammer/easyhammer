#include "EasyHammer/Pointfile.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

static bool test_pointfile_parse() {
    // Write a sample .lin file
    std::filesystem::path tmpPath = std::filesystem::temp_directory_path() / "eh_test_lin.lin";
    {
        std::ofstream out(tmpPath);
        out << "100 200 300\n";
        out << "150 250 350\n";
        out << "200 300 400\n";
        out << "\n";  // separator
        out << "500 600 700\n";
        out << "550 650 750\n";
    }

    Pointfile pf = ReadPointfile(tmpPath);
    std::filesystem::remove(tmpPath);

    bool ok = pf.paths.size() == 2;
    if (ok) ok = pf.paths[0].points.size() == 3;
    if (ok) ok = pf.paths[1].points.size() == 2;
    if (ok) ok = pf.totalPoints() == 5;

    // Verify coordinates
    if (ok) ok = pf.paths[0].points[0] == glm::vec3(100.f, 200.f, 300.f);
    if (ok) ok = pf.paths[0].points[2] == glm::vec3(200.f, 300.f, 400.f);
    if (ok) ok = pf.paths[1].points[0] == glm::vec3(500.f, 600.f, 700.f);

    printf("  pointfile_parse: %s (paths=%zu points=%zu)\n",
           ok ? "PASS" : "FAIL", pf.paths.size(), pf.totalPoints());
    return ok;
}

static bool test_pointfile_empty() {
    Pointfile pf = ReadPointfile("/nonexistent/path/to/file.lin");
    bool ok = pf.empty() && pf.totalPoints() == 0;
    printf("  pointfile_empty: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
