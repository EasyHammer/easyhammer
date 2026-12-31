#include "EasyHammer/MCPServer.h"
#include "EasyHammer/Json.h"
#include "EasyHammer/VMF.h"

#include <cstdio>
#include <filesystem>
#include <string>

static bool test_json_roundtrip() {
    using namespace EasyHammerJson;
    std::string error;
    Value value = Value::parse("{\"a\":1,\"b\":[true,null,\"x\\n\\u00e9\"],\"c\":{\"d\":-2.5e2}}", &error);
    bool ok = error.empty() && value.isObject() && value["a"].asInt() == 1 &&
              value["b"].isArray() && value["b"].size() == 3 &&
              value["b"][0].asBool() && value["b"][1].isNull() &&
              value["b"][2].asString() == std::string("x\n\xc3\xa9") &&
              value["c"]["d"].asDouble() == -250.0;
    const std::string dumped = value.dump();
    Value again = Value::parse(dumped, &error);
    ok = ok && error.empty() && again["c"]["d"].asDouble() == -250.0 && again["b"][2].asString() == value["b"][2].asString();
    Value bad = Value::parse("{\"broken\": }", &error);
    ok = ok && !error.empty() && bad.isNull();
    printf("  json_roundtrip: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_mcp_tool_catalog() {
    using namespace EasyHammerJson;
    Value tools = Value::parse(ListMCPToolsJson());
    bool ok = tools.isArray() && tools.size() > 20;
    bool sawScreenshot = false, sawRotate = false, sawMove = false, sawGet = false, sawSet = false;
    if (ok) for (const auto& tool : tools.array()) {
        if (!tool.isObject()) { ok = false; break; }
        const std::string name = tool["name"].asString();
        if (!tool["inputSchema"].isObject()) ok = false;
        if (name == "screenshot") sawScreenshot = true;
        if (name == "rotate_entity") sawRotate = true;
        if (name == "move_entity") sawMove = true;
        if (name == "get_entity") sawGet = true;
        if (name == "set_entity_property") sawSet = true;
    }
    ok = ok && sawScreenshot && sawRotate && sawMove && sawGet && sawSet;
    printf("  mcp_tool_catalog: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static bool test_mcp_file_tools() {
    using namespace EasyHammerJson;
    const auto path = std::filesystem::temp_directory_path() / "easyhammer_test_mcp.vmf";
    KVDocument doc;
    KVElement world("world", "");
    AddChild(world, "id", "1");
    AddChild(world, "classname", "worldspawn");
    doc.root.push_back(std::move(world));
    KVElement ent("entity", "");
    AddChild(ent, "id", "10");
    AddChild(ent, "classname", "prop_dynamic");
    AddChild(ent, "targetname", "test_prop");
    AddChild(ent, "origin", "64 32 16");
    AddChild(ent, "angles", "0 90 0");
    AddChild(ent, "model", "models/props/faith_plate.mdl");
    doc.root.push_back(std::move(ent));
    if (!::SaveVMF(path, doc)) return false;
    const std::string p = path.string();

    auto call = [&](const std::string& tool, const std::string& argsJson) {
        return Value::parse(CallMCPTool(tool, argsJson));
    };
    auto argsWithPath = [&](const std::string& extra) {
        return std::string("{\"path\":\"") + p + "\"" + (extra.empty() ? "" : "," + extra) + "}";
    };

    auto payload = [](const Value& result) {
        return Value::parse(result["content"][0]["text"].asString());
    };
    bool ok = true;
    Value info = call("get_map_info", argsWithPath(""));
    ok = ok && !info["isError"].asBool(true) && payload(info)["entities"].asInt() == 1;

    Value listed = call("list_entities", argsWithPath("\"classname\":\"prop_dynamic\""));
    Value listedData = payload(listed);
    ok = ok && listedData["count"].asInt() == 1 && listedData["entities"][0]["targetname"].asString() == "test_prop";

    Value set = call("set_entity_property", argsWithPath("\"id\":10,\"key\":\"skin\",\"value\":\"2\""));
    ok = ok && payload(set)["properties"]["skin"].asString() == "2";

    Value moved = call("move_entity", argsWithPath("\"id\":10,\"delta\":[0,0,16]"));
    Value movedData = payload(moved);
    ok = ok && movedData["origin"][0].asInt() == 64 && movedData["origin"][1].asInt() == 32 && movedData["origin"][2].asInt() == 32;

    Value angled = call("set_entity_angles", argsWithPath("\"id\":10,\"angles\":[10,20,30]"));
    Value angledData = payload(angled);
    ok = ok && angledData["angles"][0].asInt() == 10 && angledData["angles"][1].asInt() == 20 && angledData["angles"][2].asInt() == 30;

    Value rotated = call("rotate_entity", argsWithPath("\"id\":10,\"axis\":\"z\",\"angle\":90"));
    ok = ok && payload(rotated)["angles"].isArray();

    Value added = call("add_entity", argsWithPath("\"classname\":\"prop_button\",\"origin\":[0,0,64],\"angles\":[0,45,0]"));
    ok = ok && added["content"][0]["text"].asString().find("Entity added") != std::string::npos;

    KVDocument verify;
    ok = ok && ::LoadVMF(path, verify);
    int count = 0;
    if (ok) for (const auto& e : verify.root) if (e.key == "entity") ++count;
    ok = ok && count == 2;

    Value deleted = call("delete_entity", argsWithPath("\"id\":10"));
    ok = ok && deleted["content"][0]["text"].asString().find("Entity deleted") != std::string::npos;
    KVDocument verify2;
    ok = ok && ::LoadVMF(path, verify2) && [&]() {
        int n = 0; for (const auto& e : verify2.root) if (e.key == "entity") ++n; return n == 1;
    }();

    std::error_code ec;
    std::filesystem::remove(path, ec);
    printf("  mcp_file_tools: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
