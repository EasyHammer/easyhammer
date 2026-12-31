#include "test_planes.cpp"
#include "test_editor.cpp"
#include "test_vmf.cpp"
#include "test_pointfile.cpp"
#include "test_studio_skinning.cpp"
#include "test_vpk.cpp"
#include "test_transforms.cpp"
#include "test_mcp.cpp"

int main() {
    int failed = 0;

    printf("=== Plane Math Tests ===\n");
    if (!test_plane_from_points()) { printf("FAIL: plane_from_points\n"); failed++; }
    if (!test_plane_evaluate()) { printf("FAIL: plane_evaluate\n"); failed++; }
    if (!test_plane_flip()) { printf("FAIL: plane_flip\n"); failed++; }
    if (!test_aabb_intersects_plane()) { printf("FAIL: aabb_intersects_plane\n"); failed++; }
    if (!test_brush_contains()) { printf("FAIL: brush_contains\n"); failed++; }
    if (!test_brush_compute_bounds()) { printf("FAIL: brush_compute_bounds\n"); failed++; }
    if (!test_brush_compute_bounds_empty()) { printf("FAIL: brush_compute_bounds_empty\n"); failed++; }
    if (!test_brush_clip_by_plane()) { printf("FAIL: brush_clip_by_plane\n"); failed++; }

    printf("\n=== VMF Round-Trip Tests ===\n");
    if (!test_vmf_roundtrip()) { printf("FAIL: vmf_roundtrip\n"); failed++; }
    if (!test_keyvalues_parse()) { printf("FAIL: keyvalues_parse\n"); failed++; }
    if (!test_keyvalues_write()) { printf("FAIL: keyvalues_write\n"); failed++; }

    printf("\n=== Pointfile Tests ===\n");
    if (!test_pointfile_parse()) { printf("FAIL: pointfile_parse\n"); failed++; }
    if (!test_pointfile_empty()) { printf("FAIL: pointfile_empty\n"); failed++; }

    printf("\n=== Editor Tests ===\n");
    if (!test_connection_roundtrip()) failed++;
    if (!test_rotated_brush()) failed++;

    printf("\n=== Studio Model Skinning Tests ===\n");
    if (!test_studio_bind_pose_skinning()) failed++;
    if (!test_studio_animated_pose_skinning()) failed++;
    if (!test_studio_compressed_quat64()) failed++;

    printf("\n=== VPK Tests ===\n");
    if (!test_vpk_preload_entries()) failed++;

    printf("\n=== Source Transform Tests ===\n");
    if (!test_vmf_angle_parse()) failed++;
    if (!test_source_euler_order()) failed++;
    if (!test_basis_similarity()) failed++;
    if (!test_model_forward_axis()) failed++;

    printf("\n=== MCP Tests ===\n");
    if (!test_json_roundtrip()) failed++;
    if (!test_mcp_tool_catalog()) failed++;
    if (!test_mcp_file_tools()) failed++;

    printf("\n=== Results: %d failed ===\n", failed);
    return failed ? 1 : 0;
}
