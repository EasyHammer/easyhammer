#include "EasyHammer/MCPServer.h"
#include "EasyHammer/Json.h"
#include "EasyHammer/VMF.h"
#include "EasyHammer/SourceTransform.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>
#endif

using Json = EasyHammerJson::Value;

namespace {

// ---------------------------------------------------------------------------
// Result helpers
// ---------------------------------------------------------------------------

Json MakeTextResult(const std::string& text, bool isError = false) {
    Json result = Json::ObjectValue();
    Json content = Json::ArrayValue();
    Json item = Json::ObjectValue();
    item["type"] = "text";
    item["text"] = text;
    content.push_back(std::move(item));
    result["content"] = std::move(content);
    result["isError"] = isError;
    return result;
}

Json MakeErrorResult(const std::string& message) {
    return MakeTextResult("Error: " + message, true);
}

std::string ResultJson(const Json& result) { return result.dump(); }

// ---------------------------------------------------------------------------
// Tool catalogue
// ---------------------------------------------------------------------------

Json Prop(const std::string& type, const std::string& description) {
    Json p = Json::ObjectValue();
    p["type"] = type;
    p["description"] = description;
    return p;
}

Json Vec3Prop(const std::string& description) {
    Json p = Json::ObjectValue();
    p["type"] = "array";
    p["description"] = description;
    p["items"] = Prop("number", "value");
    p["minItems"] = 3;
    p["maxItems"] = 3;
    return p;
}

Json EntityRefProps() {
    return Json::ObjectValue();
}

Json MakeTool(const std::string& name, const std::string& description,
              Json properties = Json::ObjectValue(), Json required = Json::ArrayValue()) {
    Json tool = Json::ObjectValue();
    tool["name"] = name;
    tool["description"] = description;
    Json schema = Json::ObjectValue();
    schema["type"] = "object";
    schema["properties"] = std::move(properties);
    if (required.size() > 0) schema["required"] = std::move(required);
    tool["inputSchema"] = std::move(schema);
    return tool;
}

Json Required(std::initializer_list<const char*> names) {
    Json req = Json::ArrayValue();
    for (const char* name : names) req.push_back(name);
    return req;
}

Json EntityRefSchema() {
    Json p = Json::ObjectValue();
    p["id"] = Prop("integer", "Entity id shown in EasyHammer and in the VMF 'id' key");
    p["targetname"] = Prop("string", "Entity targetname (exact match, or unique substring)");
    p["index"] = Prop("integer", "Zero-based entity index in the VMF (for file-based tools)");
    return p;
}

void AddEntityRefProps(Json& props) {
    const Json schema = EntityRefSchema();
    for (const auto& [key, value] : schema.object()) props[key] = value;
}

std::string BuildToolsJson() {
    Json tools = Json::ArrayValue();

    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path. Only needed in headless file mode; the live editor uses its open map.");
        tools.push_back(MakeTool("get_map_info",
            "Get a summary of the current map: path, entity/brush counts, selection, camera, Portal 2 asset status and editor mode.", props));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["classname"] = Prop("string", "Filter by exact entity classname (e.g. prop_dynamic, trigger_catapult).");
        props["targetname"] = Prop("string", "Filter by targetname substring.");
        props["query"] = Prop("string", "Case-insensitive substring matched against classname, targetname and model.");
        props["near"] = Vec3Prop("Only return entities within radius of this world point.");
        props["radius"] = Prop("number", "Search radius for 'near' (default 512).");
        props["include_properties"] = Prop("boolean", "Include all keyvalues for each entity (default false).");
        props["limit"] = Prop("integer", "Maximum entities to return (default 500).");
        tools.push_back(MakeTool("list_entities",
            "List map entities with id, classname, targetname, origin, Source Pitch/Yaw/Roll angles, model, bounds and selection state. Use this to find entities before editing.", props));
    }
    {
        Json props = EntityRefSchema();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        tools.push_back(MakeTool("get_entity",
            "Get one entity's complete keyvalues, origin, angles, resolved model, world bounds, solid volumes and entity I/O connections. Identify it by id, targetname or index.",
            props, Required({"id"})));
    }
    {
        tools.push_back(MakeTool("get_selection", "Return the ids of the currently selected entities and brushes in the live editor."));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["include_selected"] = Prop("boolean", "Include whether each brush is selected.");
        tools.push_back(MakeTool("list_brushes", "List world brushes with id, bounds center/min/max, size, face materials and selected state.", props));
    }
    {
        Json props = Json::ObjectValue();
        AddEntityRefProps(props);
        props["brush_id"] = Prop("integer", "Brush id (for list_brushes ids).");
        props["path"] = Prop("string", "VMF path for headless file mode.");
        tools.push_back(MakeTool("get_brush", "Get one brush's planes and face materials. Identify by brush_id (live) or index/brush_id (file mode).", props, Required({"brush_id"})));
    }
    {
        Json props = Json::ObjectValue();
        AddEntityRefProps(props);
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["key"] = Prop("string", "Keyvalue name. 'origin', 'angles', 'targetname' and 'classname' are supported and kept in sync with the entity transform.");
        props["value"] = Prop("string", "New string value (numbers are converted automatically).");
        tools.push_back(MakeTool("set_entity_property",
            "Set a single keyvalue on an entity. In the live editor this immediately updates the rendered entity and is persisted when the map is saved. In headless file mode the VMF file is saved immediately.",
            props, Required({"key", "value"})));
    }
    {
        Json props = Json::ObjectValue();
        AddEntityRefProps(props);
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["properties"] = Prop("object", "Map of key -> value (string/number/bool). A null value deletes the key.");
        tools.push_back(MakeTool("set_entity_properties", "Set or delete multiple keyvalues on an entity in one call.", props, Required({"properties"})));
    }
    {
        Json props = Json::ObjectValue();
        AddEntityRefProps(props);
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["key"] = Prop("string", "Keyvalue to remove.");
        tools.push_back(MakeTool("delete_entity_property", "Delete a keyvalue from an entity (the key will fall back to its class default in game).", props, Required({"key"})));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["classname"] = Prop("string", "Source entity classname, e.g. prop_dynamic, info_player_start, trigger_catapult.");
        props["origin"] = Vec3Prop("World position [x,y,z] in Source units (default [0,0,0]).");
        props["angles"] = Vec3Prop("VMF angles as [pitch,yaw,roll] in degrees (default [0,0,0]).");
        props["targetname"] = Prop("string", "Optional targetname. Defaults to a unique <classname>_<id>.");
        props["model"] = Prop("string", "Optional model keyvalue, e.g. models/props/faith_plate.mdl.");
        props["properties"] = Prop("object", "Additional keyvalues to set on the new entity.");
        props["id"] = Prop("integer", "Optional explicit entity id (must be unused).");
        tools.push_back(MakeTool("add_entity",
            "Create a new entity, select it in the live editor and return its id and full description. FGD defaults are applied in the live editor.",
            props, Required({"classname"})));
    }
    {
        Json props = EntityRefSchema();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        tools.push_back(MakeTool("delete_entity", "Delete an entity (and any Faith Plate partner entities/links).", props, Required({"id"})));
    }
    {
        Json props = EntityRefSchema();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["classname"] = Prop("string", "New Source classname.");
        tools.push_back(MakeTool("set_entity_class", "Change an entity's classname, preserving its targetname and re-initializing FGD defaults where available.", props, Required({"classname"})));
    }
    {
        Json props = EntityRefSchema();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["origin"] = Vec3Prop("Absolute world position [x,y,z].");
        props["delta"] = Vec3Prop("Offset to add to the current position [dx,dy,dz].");
        tools.push_back(MakeTool("move_entity", "Move an entity to an absolute origin or by a world-space delta. Faith Plate partners move together.", props));
    }
    {
        Json props = EntityRefSchema();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["angles"] = Vec3Prop("Absolute VMF angles as [pitch,yaw,roll] in degrees.");
        tools.push_back(MakeTool("set_entity_angles", "Set an entity's orientation in Source VMF Pitch/Yaw/Roll (degrees).", props, Required({"angles"})));
    }
    {
        Json props = EntityRefSchema();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["axis"] = Prop("string", "Rotation axis: 'x', 'y', 'z' (world axes) or a [x,y,z] vector. Default 'z'.");
        props["angle"] = Prop("number", "Right-hand-rule rotation in degrees around the world axis.");
        props["pivot"] = Vec3Prop("Optional world-space pivot. If provided, the entity origin also orbits the pivot.");
        tools.push_back(MakeTool("rotate_entity", "Rotate an entity around a world axis (the same operation as the editor rotate gizmo), updating Source Pitch/Yaw/Roll and optionally orbiting a pivot.", props, Required({"angle"})));
    }
    {
        Json props = Json::ObjectValue();
        props["ids"] = Prop("array", "Entity ids to select.");
        props["targetnames"] = Prop("array", "Targetnames to select.");
        props["clear_first"] = Prop("boolean", "Clear existing selection first (default true).");
        tools.push_back(MakeTool("select_entities", "Select entities in the live editor so the user can see them highlighted and the AI can frame/screenshot them.", props));
    }
    {
        tools.push_back(MakeTool("clear_selection", "Clear the editor selection."));
    }
    {
        Json props = Json::ObjectValue();
        props["min"] = Vec3Prop("Minimum corner [x,y,z].");
        props["max"] = Vec3Prop("Maximum corner [x,y,z].");
        props["material"] = Prop("string", "Material applied to all faces (default concrete/concrete_bts_modular_wall001a).");
        tools.push_back(MakeTool("create_brush", "Create an axis-aligned box world brush in the live editor and return its id and bounds.", props, Required({"min", "max"})));
    }
    {
        Json props = Json::ObjectValue();
        props["id"] = Prop("integer", "Brush id.");
        tools.push_back(MakeTool("delete_brush", "Delete a world brush by id.", props, Required({"id"})));
    }
    {
        Json props = Json::ObjectValue();
        props["id"] = Prop("integer", "Brush id.");
        props["material"] = Prop("string", "Material path, e.g. concrete/concrete_bts_modular_wall001a.");
        props["face"] = Prop("integer", "Optional face index 0-5; omitted applies to all faces.");
        tools.push_back(MakeTool("set_brush_material", "Set the material on one or all faces of a world brush.", props, Required({"id", "material"})));
    }
    {
        Json props = Json::ObjectValue();
        props["id"] = Prop("integer", "Brush id.");
        props["center"] = Vec3Prop("Absolute center position [x,y,z].");
        props["delta"] = Vec3Prop("Offset to add to the brush bounds center.");
        tools.push_back(MakeTool("move_brush", "Move a world brush to an absolute bounds center or by a delta.", props, Required({"id"})));
    }
    {
        Json props = Json::ObjectValue();
        props["id"] = Prop("integer", "Brush id.");
        props["axis"] = Prop("string", "World axis 'x', 'y', 'z' or [x,y,z].");
        props["angle"] = Prop("number", "Rotation in degrees.");
        props["pivot"] = Vec3Prop("Optional pivot; defaults to the brush bounds center.");
        tools.push_back(MakeTool("rotate_brush", "Rotate a world brush around a world axis.", props, Required({"id", "angle"})));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        tools.push_back(MakeTool("list_connections", "List entity I/O connections (output -> target/input, parameter, delay).", props));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["source"] = Prop("string", "Source entity id or targetname.");
        props["source_id"] = Prop("integer", "Source entity id (alternative to source).");
        props["target"] = Prop("string", "Destination entity id or targetname.");
        props["target_id"] = Prop("integer", "Destination entity id (alternative to target).");
        props["output"] = Prop("string", "Output name, e.g. OnTrigger or OnPressed.");
        props["input"] = Prop("string", "Input name, e.g. Open, SetAnimation, Trigger.");
        props["parameter"] = Prop("string", "Optional input parameter.");
        props["delay"] = Prop("number", "Delay in seconds (default 0).");
        props["times_to_fire"] = Prop("integer", "Fire count, -1 for infinite (default -1).");
        tools.push_back(MakeTool("add_connection", "Add an entity I/O connection between two entities.", props, Required({"output", "input"})));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        props["index"] = Prop("integer", "Connection index from list_connections.");
        tools.push_back(MakeTool("remove_connection", "Remove an entity I/O connection by index.", props, Required({"index"})));
    }
    {
        Json props = Json::ObjectValue();
        props["filter"] = Prop("string", "Case-insensitive substring filter on classname/description.");
        props["limit"] = Prop("integer", "Maximum classes to return (default 200).");
        tools.push_back(MakeTool("list_entity_classes", "List entity classes parsed from the loaded Portal 2 FGD so the AI can choose valid classnames and understand fields.", props));
    }
    {
        Json props = Json::ObjectValue();
        props["classname"] = Prop("string", "Entity classname from list_entity_classes.");
        tools.push_back(MakeTool("get_entity_class", "Describe an FGD entity class: description, fields with types/defaults/descriptions, spawnflags groups, inputs and outputs.", props, Required({"classname"})));
    }
    {
        Json props = Json::ObjectValue();
        props["view"] = Prop("string", "'3d', 'top', 'front' or 'side' (default '3d').");
        props["eye"] = Vec3Prop("Optional 3D camera position [x,y,z].");
        props["target"] = Vec3Prop("Optional 3D look-at point [x,y,z].");
        props["fov"] = Prop("number", "Optional 3D field of view in degrees (15-120).");
        props["ortho_size"] = Prop("number", "Optional vertical world span for 2D views.");
        props["pan"] = Prop("array", "Optional 2D pan [u,v] in view plane units.");
        tools.push_back(MakeTool("set_camera", "Move the live editor camera for a viewport. Use with screenshot to give the AI a specific view.", props));
    }
    {
        Json props = EntityRefSchema();
        props["view"] = Prop("string", "'3d' (default), 'top', 'front', 'side' or 'all'.");
        props["distance"] = Prop("number", "Optional orbit distance for the 3D camera (default auto).");
        props["yaw"] = Prop("number", "Optional camera yaw around the target in degrees (default 45).");
        props["pitch"] = Prop("number", "Optional camera pitch around the target in degrees (default 30).");
        tools.push_back(MakeTool("focus_entity", "Frame one entity (or the current selection when no entity ref is given) in the live viewports.", props));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path for headless file mode.");
        tools.push_back(MakeTool("frame_map", "Frame the whole map in all live editor viewports.", props));
    }
    {
        Json props = Json::ObjectValue();
        props["view"] = Prop("string", "'3d' (default), 'top', 'front', 'side' or 'all'. 'all' returns four images.");
        props["width"] = Prop("integer", "Image width in pixels (default 1280, max 2048).");
        props["height"] = Prop("integer", "Image height in pixels (default 720, max 2048).");
        props["eye"] = Vec3Prop("Optional temporary 3D camera eye.");
        props["target"] = Vec3Prop("Optional temporary 3D look-at point.");
        props["fov"] = Prop("number", "Optional temporary 3D FOV in degrees.");
        props["entity"] = EntityRefSchema();
        tools.push_back(MakeTool("screenshot",
            "Render the live editor viewport(s) to PNG images returned as MCP image content (base64). Use this to visually inspect brush geometry, entity placement, rotations, lighting/colors and connection overlays. Optional eye/target/fov override the 3D camera for just this capture; optional entity focuses on that entity.",
            props));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "Optional Save As path. Without it the current map path is used.");
        tools.push_back(MakeTool("save_map", "Save the live map to VMF on disk, updating the current map path when 'path' is provided.", props));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF file to open.");
        tools.push_back(MakeTool("open_map", "Open a VMF file in the live editor (replaces the current map).", props, Required({"path"})));
    }
    {
        Json props = Json::ObjectValue();
        props["starter"] = Prop("boolean", "Create the starter room (default false = empty world).");
        props["create_starter_room"] = Prop("boolean", "Alias for starter.");
        tools.push_back(MakeTool("new_map", "Start a new map in the live editor. By default the new map is empty.", props));
    }
    {
        tools.push_back(MakeTool("undo", "Undo the last live editor operation."));
        tools.push_back(MakeTool("redo", "Redo the last undone live editor operation."));
    }
    {
        Json props = Json::ObjectValue();
        props["path"] = Prop("string", "VMF path to inspect in headless file mode.");
        tools.push_back(MakeTool("inspect_map", "Alias for get_map_info kept for older clients.", props));
    }

    return tools.dump();
}

// ---------------------------------------------------------------------------
// Headless VMF file fallback (used when no live editor is attached)
// ---------------------------------------------------------------------------

std::string ValueString(const Json& v) {
    if (v.isString()) return v.asString();
    if (v.isNumber()) return Json::Number(v.asDouble());
    if (v.isBool()) return v.asBool() ? "1" : "0";
    return {};
}

glm::vec3 ParseVec3Arg(const Json* v, const glm::vec3& fallback) {
    if (!v) return fallback;
    if (v->isArray() && v->size() >= 3)
        return glm::vec3((float)(*v)[0].asDouble(), (float)(*v)[1].asDouble(), (float)(*v)[2].asDouble());
    if (v->isString()) {
        float x = fallback.x, y = fallback.y, z = fallback.z;
        if (std::sscanf(v->asString().c_str(), "%f %f %f", &x, &y, &z) >= 1) return glm::vec3(x, y, z);
    }
    return fallback;
}

Json Vec3Json(const glm::vec3& v) {
    Json a = Json::ArrayValue();
    a.push_back(v.x); a.push_back(v.y); a.push_back(v.z);
    return a;
}

std::string FormatVec3(const glm::vec3& v) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%.2f %.2f %.2f", v.x, v.y, v.z);
    return buf;
}

glm::vec3 ParseOrigin(const KVElement& entity) {
    glm::vec3 origin(0.f);
    if (const KVElement* node = FindChild(entity, "origin"))
        std::sscanf(node->value.c_str(), "%f %f %f", &origin.x, &origin.y, &origin.z);
    return origin;
}

SourceTransform::Angles ParseEntityAngles(const KVElement& entity) {
    if (const KVElement* node = FindChild(entity, "angles"))
        return SourceTransform::ParseAngles(node->value);
    return {};
}

Json AnglesJson(const SourceTransform::Angles& angles) {
    Json a = Json::ArrayValue();
    a.push_back(angles.pitch); a.push_back(angles.yaw); a.push_back(angles.roll);
    return a;
}

void SetKV(KVElement& entity, const std::string& key, const std::string& value) {
    if (KVElement* node = FindChild(entity, key)) { node->value = value; return; }
    AddChild(entity, key, value);
}

bool RemoveKV(KVElement& entity, const std::string& key) {
    auto& children = entity.children;
    for (auto it = children.begin(); it != children.end(); ++it) {
        if (it->key == key) { children.erase(it); return true; }
    }
    return false;
}

struct VMFEntityList {
    std::vector<KVElement*> entities;
    KVElement* world = nullptr;
};

VMFEntityList CollectVMFEntities(KVDocument& doc) {
    VMFEntityList list;
    for (auto& root : doc.root) {
        if (root.key == "world") {
            list.world = &root;
            for (auto& child : root.children)
                if (child.key == "entity") list.entities.push_back(&child);
        }
    }
    for (auto& root : doc.root)
        if (root.key == "entity") list.entities.push_back(&root);
    return list;
}

KVElement* FindVMFEntity(VMFEntityList& list, const Json& args, std::string* error = nullptr) {
    if (const Json* index = args.find("index"); index && index->isNumber()) {
        const long long i = index->asInt(-1);
        if (i >= 0 && i < (long long)list.entities.size()) return list.entities[(size_t)i];
        if (error) *error = "entity index out of range";
        return nullptr;
    }
    if (const Json* id = args.find("id"); id && !id->isNull()) {
        const std::string wanted = ValueString(*id);
        for (auto* e : list.entities) {
            const KVElement* node = FindChild(*e, "id");
            if (node && node->value == wanted) return e;
        }
        // Accept the numeric id as a zero-based index too when the VMF has no ids.
        if (id->isNumber()) {
            const long long i = id->asInt(-1);
            if (i >= 0 && i < (long long)list.entities.size()) {
                bool anyIds = false;
                for (auto* e : list.entities) if (FindChild(*e, "id")) { anyIds = true; break; }
                if (!anyIds) return list.entities[(size_t)i];
            }
        }
    }
    if (const Json* target = args.find("targetname"); target && target->isString()) {
        const std::string wanted = target->asString();
        for (auto* e : list.entities) {
            const KVElement* node = FindChild(*e, "targetname");
            if (node && node->value == wanted) return e;
        }
        for (auto* e : list.entities) {
            const KVElement* node = FindChild(*e, "targetname");
            if (node && !wanted.empty() && node->value.find(wanted) != std::string::npos) return e;
        }
    }
    if (error) *error = "entity not found (provide id, targetname or index)";
    return nullptr;
}

Json VMFEntityToJson(const KVElement& entity, int index, bool includeProperties = true) {
    Json out = Json::ObjectValue();
    int id = index;
    if (const KVElement* node = FindChild(entity, "id")) {
        id = std::atoi(node->value.c_str());
        out["id"] = id;
    } else {
        out["id"] = id;
    }
    out["index"] = index;
    std::string classname, targetname, model;
    Json properties = Json::ObjectValue();
    for (const auto& kv : entity.children) {
        if (kv.key == "solid" || kv.key == "connections") continue;
        if (kv.key == "classname") classname = kv.value;
        else if (kv.key == "targetname") targetname = kv.value;
        else if (kv.key == "model") model = kv.value;
        properties[kv.key] = kv.value;
    }
    out["classname"] = classname;
    out["targetname"] = targetname;
    out["origin"] = Vec3Json(ParseOrigin(entity));
    out["angles"] = AnglesJson(ParseEntityAngles(entity));
    if (!model.empty()) out["model"] = model;
    if (includeProperties) out["properties"] = std::move(properties);
    return out;
}

std::string RequirePath(const Json& args, std::filesystem::path& path) {
    const Json* p = args.find("path");
    if (!p || !p->isString() || p->asString().empty())
        throw std::runtime_error("path is required when no live EasyHammer editor is attached");
    path = p->asString();
    return path.string();
}

std::string FallbackCall(const std::string& tool, const Json& args) {
    try {
        if (tool == "inspect_map") {
            std::filesystem::path path;
            RequirePath(args, path);
            KVDocument doc;
            if (!LoadVMF(path, doc)) throw std::runtime_error("Unable to read VMF path");
            auto list = CollectVMFEntities(doc);
            int solids = 0;
            for (const auto& e : list.entities) solids += (int)FindChildren(*e, "solid").size();
            if (list.world) solids += (int)FindChildren(*list.world, "solid").size();
            Json out = Json::ObjectValue();
            out["path"] = path.string();
            out["entities"] = (long long)list.entities.size();
            out["brushes"] = solids;
            out["mode"] = "file";
            return ResultJson(MakeTextResult("VMF loaded; entities=" + std::to_string(list.entities.size()) +
                                             ", world blocks=" + std::to_string(solids) + "\n" + out.dump(true)));
        }
        if (tool == "get_map_info") {
            std::filesystem::path path;
            RequirePath(args, path);
            KVDocument doc;
            if (!LoadVMF(path, doc)) throw std::runtime_error("Unable to read VMF path");
            auto list = CollectVMFEntities(doc);
            int solids = 0;
            for (const auto& e : list.entities) solids += (int)FindChildren(*e, "solid").size();
            if (list.world) solids += (int)FindChildren(*list.world, "solid").size();
            Json out = Json::ObjectValue();
            out["path"] = path.string();
            out["entities"] = (long long)list.entities.size();
            out["brushes"] = solids;
            out["mode"] = "file";
            return ResultJson(MakeTextResult(out.dump(true)));
        }
        if (tool == "list_entities") {
            std::filesystem::path path;
            RequirePath(args, path);
            KVDocument doc;
            if (!LoadVMF(path, doc)) throw std::runtime_error("Unable to read VMF path");
            auto list = CollectVMFEntities(doc);
            const Json* classFilter = args.find("classname");
            const Json* targetFilter = args.find("targetname");
            const Json* query = args.find("query");
            std::string q = query && query->isString() ? query->asString() : std::string{};
            std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            const bool includeProps = args.find("include_properties") && args["include_properties"].asBool();
            int limit = args.find("limit") ? (int)args["limit"].asInt(500) : 500;
            bool hasNear = args.find("near") && args["near"].isArray();
            glm::vec3 nearPoint = ParseVec3Arg(args.find("near"), glm::vec3(0.f));
            float radius = args.find("radius") ? (float)args["radius"].asDouble(512.0) : 512.f;
            Json entities = Json::ArrayValue();
            for (int i = 0; i < (int)list.entities.size() && (int)entities.size() < limit; ++i) {
                const KVElement& e = *list.entities[(size_t)i];
                const KVElement* cn = FindChild(e, "classname");
                const KVElement* tn = FindChild(e, "targetname");
                const KVElement* model = FindChild(e, "model");
                if (classFilter && classFilter->isString() && (!cn || cn->value != classFilter->asString())) continue;
                if (targetFilter && targetFilter->isString() && (!tn || tn->value.find(targetFilter->asString()) == std::string::npos)) continue;
                if (!q.empty()) {
                    std::string hay = (cn ? cn->value : "") + " " + (tn ? tn->value : "") + " " + (model ? model->value : "");
                    std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                    if (hay.find(q) == std::string::npos) continue;
                }
                if (hasNear && glm::distance(ParseOrigin(e), nearPoint) > radius) continue;
                entities.push_back(VMFEntityToJson(e, i, includeProps));
            }
            Json out = Json::ObjectValue();
            out["path"] = path.string();
            out["count"] = (long long)entities.size();
            out["entities"] = std::move(entities);
            return ResultJson(MakeTextResult(out.dump(true)));
        }
        if (tool == "get_entity") {
            std::filesystem::path path;
            RequirePath(args, path);
            KVDocument doc;
            if (!LoadVMF(path, doc)) throw std::runtime_error("Unable to read VMF path");
            auto list = CollectVMFEntities(doc);
            std::string error;
            KVElement* entity = FindVMFEntity(list, args, &error);
            if (!entity) throw std::runtime_error(error);
            int index = 0;
            for (int i = 0; i < (int)list.entities.size(); ++i) if (list.entities[(size_t)i] == entity) { index = i; break; }
            Json out = VMFEntityToJson(*entity, index, true);
            if (!FindChild(*entity, "id")) out["id"] = index;
            return ResultJson(MakeTextResult(out.dump(true)));
        }
        if (tool == "set_entity_property" || tool == "set_entity_properties" || tool == "delete_entity_property" ||
            tool == "add_entity" || tool == "delete_entity" || tool == "set_entity_class" ||
            tool == "move_entity" || tool == "set_entity_angles" || tool == "rotate_entity") {
            std::filesystem::path path;
            RequirePath(args, path);
            KVDocument doc;
            if (!LoadVMF(path, doc)) throw std::runtime_error("Unable to read VMF path");
            auto list = CollectVMFEntities(doc);
            if (tool == "add_entity") {
                const Json* cn = args.find("classname");
                if (!cn || !cn->isString() || cn->asString().empty()) throw std::runtime_error("classname required");
                int maxId = 0;
                for (const auto& e : list.entities) {
                    if (const KVElement* id = FindChild(*e, "id")) maxId = std::max(maxId, std::atoi(id->value.c_str()));
                    for (const auto& solid : FindChildren(*e, "solid"))
                        if (const KVElement* id = FindChild(*solid, "id")) maxId = std::max(maxId, std::atoi(id->value.c_str()));
                }
                if (list.world)
                    for (const auto& solid : FindChildren(*list.world, "solid"))
                        if (const KVElement* id = FindChild(*solid, "id")) maxId = std::max(maxId, std::atoi(id->value.c_str()));
                int newId = args.find("id") ? (int)args["id"].asInt(maxId + 1) : maxId + 1;
                if (newId <= 0) newId = maxId + 1;
                for (const auto& e : list.entities) {
                    if (const KVElement* id = FindChild(*e, "id"))
                        if (std::atoi(id->value.c_str()) == newId) throw std::runtime_error("entity id already in use");
                }
                KVElement entity("entity", {});
                AddChild(entity, "id", std::to_string(newId));
                AddChild(entity, "classname", cn->asString());
                if (const Json* target = args.find("targetname"); target && target->isString() && !target->asString().empty())
                    AddChild(entity, "targetname", target->asString());
                else
                    AddChild(entity, "targetname", cn->asString() + "_" + std::to_string(newId));
                if (const Json* model = args.find("model"); model && model->isString() && !model->asString().empty())
                    AddChild(entity, "model", model->asString());
                AddChild(entity, "origin", FormatVec3(ParseVec3Arg(args.find("origin"), glm::vec3(0.f))));
                SourceTransform::Angles angles;
                if (const Json* a = args.find("angles")) {
                    if (a->isArray() && a->size() >= 3) {
                        angles.pitch = (float)(*a)[0].asDouble();
                        angles.yaw = (float)(*a)[1].asDouble();
                        angles.roll = (float)(*a)[2].asDouble();
                    } else if (a->isString()) {
                        angles = SourceTransform::ParseAngles(a->asString());
                    }
                }
                AddChild(entity, "angles", FormatVec3(glm::vec3(angles.pitch, angles.yaw, angles.roll)));
                if (const Json* props = args.find("properties"); props && props->isObject()) {
                    for (const auto& [key, value] : props->object()) {
                        if (value.isNull()) continue;
                        SetKV(entity, key, ValueString(value));
                    }
                }
                doc.root.push_back(std::move(entity));
                if (!SaveVMF(path, doc)) throw std::runtime_error("Unable to save VMF");
                Json out = Json::ObjectValue();
                out["id"] = newId;
                out["classname"] = cn->asString();
                out["saved"] = path.string();
                return ResultJson(MakeTextResult("Entity added\n" + out.dump(true)));
            }
            std::string error;
            KVElement* entity = FindVMFEntity(list, args, &error);
            if (!entity) throw std::runtime_error(error);
            int index = 0;
            for (int i = 0; i < (int)list.entities.size(); ++i) if (list.entities[(size_t)i] == entity) { index = i; break; }
            if (tool == "delete_entity") {
                const KVElement* idNode = FindChild(*entity, "id");
                const std::string idVal = idNode ? idNode->value : std::to_string(index);
                KVElement* target = entity;
                auto eraseEntity = [&](KVDocument& d) {
                    // Remove the exact element from root or world.
                    for (auto it = d.root.begin(); it != d.root.end(); ++it) {
                        if (&*it == target) { d.root.erase(it); return true; }
                        if (it->key == "world") {
                            for (auto cit = it->children.begin(); cit != it->children.end(); ++cit)
                                if (&*cit == target) { it->children.erase(cit); return true; }
                        }
                    }
                    return false;
                };
                if (!eraseEntity(doc)) throw std::runtime_error("Unable to remove entity");
                if (!SaveVMF(path, doc)) throw std::runtime_error("Unable to save VMF");
                Json out = Json::ObjectValue();
                out["deleted_id"] = idVal;
                out["saved"] = path.string();
                return ResultJson(MakeTextResult("Entity deleted\n" + out.dump(true)));
            }
            if (tool == "set_entity_class") {
                const Json* cn = args.find("classname");
                if (!cn || !cn->isString() || cn->asString().empty()) throw std::runtime_error("classname required");
                SetKV(*entity, "classname", cn->asString());
            } else if (tool == "set_entity_property") {
                const Json* key = args.find("key");
                if (!key || !key->isString() || key->asString().empty()) throw std::runtime_error("key required");
                if (key->asString() == "id") throw std::runtime_error("id cannot be changed");
                const Json* value = args.find("value");
                SetKV(*entity, key->asString(), value ? ValueString(*value) : std::string{});
            } else if (tool == "set_entity_properties") {
                const Json* props = args.find("properties");
                if (!props || !props->isObject()) throw std::runtime_error("properties object required");
                for (const auto& [key, value] : props->object()) {
                    if (key == "id") continue;
                    if (value.isNull()) RemoveKV(*entity, key);
                    else SetKV(*entity, key, ValueString(value));
                }
            } else if (tool == "delete_entity_property") {
                const Json* key = args.find("key");
                if (!key || !key->isString() || key->asString().empty()) throw std::runtime_error("key required");
                if (key->asString() == "id" || key->asString() == "classname") throw std::runtime_error("cannot delete " + key->asString());
                RemoveKV(*entity, key->asString());
            } else if (tool == "move_entity") {
                glm::vec3 origin = ParseOrigin(*entity);
                if (const Json* delta = args.find("delta"); delta && delta->isArray())
                    origin += ParseVec3Arg(delta, glm::vec3(0.f));
                else if (const Json* target = args.find("origin"); target && target->isArray())
                    origin = ParseVec3Arg(target, origin);
                else throw std::runtime_error("origin or delta array required");
                SetKV(*entity, "origin", FormatVec3(origin));
            } else if (tool == "set_entity_angles") {
                SourceTransform::Angles angles = ParseEntityAngles(*entity);
                const Json* a = args.find("angles");
                if (a && a->isArray() && a->size() >= 3) {
                    angles.pitch = (float)(*a)[0].asDouble();
                    angles.yaw = (float)(*a)[1].asDouble();
                    angles.roll = (float)(*a)[2].asDouble();
                } else if (a) {
                    angles = SourceTransform::ParseAngles(a->asString());
                } else throw std::runtime_error("angles array required");
                SetKV(*entity, "angles", FormatVec3(glm::vec3(angles.pitch, angles.yaw, angles.roll)));
            } else if (tool == "rotate_entity") {
                double angle = args.find("angle") ? args["angle"].asDouble() : 0.0;
                glm::vec3 axis(0.f, 0.f, 1.f);
                if (const Json* axisArg = args.find("axis")) {
                    if (axisArg->isString()) {
                        std::string s = axisArg->asString();
                        if (!s.empty()) {
                            char c = (char)std::tolower((unsigned char)s[0]);
                            axis = c == 'x' ? glm::vec3(1,0,0) : c == 'y' ? glm::vec3(0,1,0) : glm::vec3(0,0,1);
                        }
                    } else if (axisArg->isArray()) axis = ParseVec3Arg(axisArg, axis);
                }
                if (glm::length(axis) < 1e-6f) axis = glm::vec3(0, 0, 1);
                axis = glm::normalize(axis);
                SourceTransform::Angles angles = ParseEntityAngles(*entity);
                const glm::mat4 current = SourceTransform::AnglesToMatrix(angles);
                const glm::mat4 rotated = glm::rotate(glm::mat4(1.f), glm::radians((float)angle), axis) * current;
                const glm::vec3 decomposed = SourceTransform::MatrixToAngles(rotated);
                float values[3] = { decomposed.x, decomposed.y, decomposed.z };
                for (float& value : values) {
                    value = std::remainder(value, 360.f);
                    if (value <= -180.f) value += 360.f;
                }
                SetKV(*entity, "angles", FormatVec3(glm::vec3(values[0], values[1], values[2])));
                if (const Json* pivotArg = args.find("pivot"); pivotArg && pivotArg->isArray()) {
                    glm::vec3 pivot = ParseVec3Arg(pivotArg, glm::vec3(0.f));
                    glm::vec3 origin = ParseOrigin(*entity);
                    const glm::mat4 orbit = glm::rotate(glm::mat4(1.f), glm::radians((float)angle), axis);
                    origin = pivot + glm::vec3(orbit * glm::vec4(origin - pivot, 1.f));
                    SetKV(*entity, "origin", FormatVec3(origin));
                }
            }
            if (!SaveVMF(path, doc)) throw std::runtime_error("Unable to save VMF");
            Json out = VMFEntityToJson(*entity, index, true);
            out["saved"] = path.string();
            return ResultJson(MakeTextResult(out.dump(true)));
        }
        if (tool == "save_map") {
            std::filesystem::path path;
            RequirePath(args, path);
            Json out = Json::ObjectValue();
            out["saved"] = path.string();
            out["mode"] = "file";
            return ResultJson(MakeTextResult("Map already saved to " + path.string() + " (headless file mode saves every edit immediately)."));
        }
        if (tool == "clear_selection" || tool == "undo" || tool == "redo" || tool == "select_entities" || tool == "select_entity") {
            return ResultJson(MakeErrorResult("This tool requires the live EasyHammer editor"));
        }
        if (tool == "screenshot" || tool == "focus_entity" || tool == "frame_map" || tool == "set_camera" ||
            tool == "new_map" || tool == "open_map" || tool == "get_selection" || tool == "list_brushes" ||
            tool == "create_brush" || tool == "delete_brush" || tool == "list_connections" ||
            tool == "list_entity_classes" || tool == "get_entity_class" || tool == "set_brush_material") {
            return ResultJson(MakeErrorResult("This tool requires the live EasyHammer editor (launch the GUI; headless --mcp only edits VMF files)"));
        }
        return ResultJson(MakeErrorResult("Unknown MCP tool: " + tool));
    } catch (const std::exception& e) {
        return ResultJson(MakeErrorResult(e.what()));
    }
}

// ---------------------------------------------------------------------------
// Live editor bridge
// ---------------------------------------------------------------------------

std::mutex gHandlerMutex;
MCPToolHandler gToolHandler;

MCPToolHandler GetToolHandler() {
    std::lock_guard<std::mutex> lock(gHandlerMutex);
    return gToolHandler;
}

// ---------------------------------------------------------------------------
// JSON-RPC / MCP protocol
// ---------------------------------------------------------------------------

std::string ResultOrThrow(const Json& id, const Json& result) {
    Json response = Json::ObjectValue();
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = result;
    return response.dump();
}

std::string ErrorResponse(const Json& id, int code, const std::string& message) {
    Json response = Json::ObjectValue();
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    Json error = Json::ObjectValue();
    error["code"] = code;
    error["message"] = message;
    response["error"] = std::move(error);
    return response.dump();
}

std::string HandleRpcMessage(const Json& message) {
    if (!message.isObject()) return ErrorResponse(Json(), -32600, "Invalid Request");
    const Json* idPtr = message.find("id");
    const bool hasId = idPtr != nullptr && !idPtr->isNull();
    const Json id = hasId ? *idPtr : Json();
    const Json* methodPtr = message.find("method");
    if (!methodPtr || !methodPtr->isString()) {
        if (!hasId) return {};
        return ErrorResponse(id, -32600, "Invalid Request");
    }
    const std::string method = methodPtr->asString();
    if (method == "notifications/initialized" || method == "notifications/cancelled" ||
        method == "notifications/progress" || method.rfind("notifications/", 0) == 0) {
        return {};
    }
    try {
        if (method == "initialize") {
            const Json* params = message.find("params");
            std::string protocol = "2024-11-05";
            if (params && params->isObject()) {
                if (const Json* p = params->find("protocolVersion"); p && p->isString() && !p->asString().empty())
                    protocol = p->asString();
            }
            Json result = Json::ObjectValue();
            result["protocolVersion"] = protocol;
            Json capabilities = Json::ObjectValue();
            Json toolsCap = Json::ObjectValue();
            toolsCap["listChanged"] = false;
            capabilities["tools"] = std::move(toolsCap);
            Json prompts = Json::ObjectValue();
            prompts["listChanged"] = false;
            capabilities["prompts"] = std::move(prompts);
            result["capabilities"] = std::move(capabilities);
            Json info = Json::ObjectValue();
            info["name"] = "easyhammer";
            info["version"] = "2.0.0";
            result["serverInfo"] = std::move(info);
            result["instructions"] =
                "EasyHammer Portal 2 map editor MCP server. Use get_map_info, list_entities and get_entity to inspect the open map, "
                "then edit with set_entity_property/set_entity_properties, add_entity, move_entity, set_entity_angles, rotate_entity, "
                "create_brush, add_connection, etc. Call screenshot to see the editor viewport. Source entities use Z-up, +X forward, "
                "and angles are VMF Pitch Yaw Roll (degrees). In headless file mode pass path=<VMF file>; the live editor edits and visualizes "
                "its currently open map and persists changes via save_map.";
            if (!hasId) return {};
            return ResultOrThrow(id, result);
        }
        if (method == "ping") return hasId ? ResultOrThrow(id, Json::ObjectValue()) : std::string{};
        if (method == "tools/list") {
            Json result = Json::ObjectValue();
            result["tools"] = Json::parse(ListMCPToolsJson());
            return hasId ? ResultOrThrow(id, result) : std::string{};
        }
        if (method == "tools/call") {
            const Json* params = message.find("params");
            if (!params || !params->isObject()) return ErrorResponse(id, -32602, "tools/call requires params");
            const Json* namePtr = params->find("name");
            if (!namePtr || !namePtr->isString() || namePtr->asString().empty())
                return ErrorResponse(id, -32602, "tools/call requires params.name");
            std::string arguments = "{}";
            if (const Json* argsPtr = params->find("arguments"); argsPtr && argsPtr->isObject())
                arguments = argsPtr->dump();
            else if (argsPtr && !argsPtr->isNull())
                return ErrorResponse(id, -32602, "tools/call params.arguments must be an object");
            const std::string toolResult = CallMCPTool(namePtr->asString(), arguments);
            Json parsed = Json::parse(toolResult);
            if (!parsed.isObject()) parsed = MakeErrorResult("Tool returned an invalid result");
            return hasId ? ResultOrThrow(id, parsed) : std::string{};
        }
        if (method == "resources/list") {
            Json result = Json::ObjectValue();
            result["resources"] = Json::ArrayValue();
            return hasId ? ResultOrThrow(id, result) : std::string{};
        }
        if (method == "prompts/list") {
            Json result = Json::ObjectValue();
            result["prompts"] = Json::ArrayValue();
            return hasId ? ResultOrThrow(id, result) : std::string{};
        }
        if (method == "logging/setLevel") return hasId ? ResultOrThrow(id, Json::ObjectValue()) : std::string{};
    } catch (const std::exception& e) {
        return hasId ? ErrorResponse(id, -32603, e.what()) : std::string{};
    }
    return hasId ? ErrorResponse(id, -32601, "Method not found: " + method) : std::string{};
}

std::string HandleRpcBody(const std::string& body, bool& emptyResponse) {
    std::string parseError;
    Json message = Json::parse(body, &parseError);
    if (!parseError.empty()) {
        emptyResponse = false;
        return ErrorResponse(Json(), -32700, "Parse error: " + parseError);
    }
    if (message.isArray()) {
        Json responses = Json::ArrayValue();
        for (const auto& item : message.array()) {
            std::string response = HandleRpcMessage(item);
            if (!response.empty()) responses.push_back(Json::parse(response));
        }
        if (responses.empty()) { emptyResponse = true; return {}; }
        emptyResponse = false;
        return responses.dump();
    }
    std::string response = HandleRpcMessage(message);
    emptyResponse = response.empty();
    return response;
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::string HttpStatusText(int code) {
    switch (code) {
        case 200: return "OK";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        default: return "OK";
    }
}

std::string MakeHttpResponse(int status, const std::string& contentType, const std::string& body) {
    std::string response = "HTTP/1.1 " + std::to_string(status) + " " + HttpStatusText(status) + "\r\n";
    if (!contentType.empty()) response += "Content-Type: " + contentType + "\r\n";
    response += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    response += "Access-Control-Allow-Origin: *\r\n";
    response += "Access-Control-Allow-Headers: Content-Type, Accept, Mcp-Session-Id, MCP-Protocol-Version\r\n";
    response += "Access-Control-Allow-Methods: POST, GET, DELETE, OPTIONS\r\n";
    response += "MCP-Protocol-Version: 2024-11-05\r\n";
    response += "Connection: close\r\n\r\n";
    response += body;
    return response;
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

std::string ListMCPToolsJson() { return BuildToolsJson(); }

void SetMCPToolHandler(MCPToolHandler handler) {
    std::lock_guard<std::mutex> lock(gHandlerMutex);
    gToolHandler = std::move(handler);
}

void ClearMCPToolHandler() {
    std::lock_guard<std::mutex> lock(gHandlerMutex);
    gToolHandler = nullptr;
}

std::string CallMCPTool(const std::string& tool, const std::string& argumentsJson) {
    std::string parseError;
    Json args = Json::parse(argumentsJson.empty() ? "{}" : argumentsJson, &parseError);
    if (!parseError.empty() || !args.isObject())
        return ResultJson(MakeErrorResult("Tool arguments must be a JSON object" + (parseError.empty() ? std::string{} : ": " + parseError)));
    auto handler = GetToolHandler();
    if (handler) {
        try {
            std::string result = handler(tool, args.dump());
            if (!result.empty()) return result;
        } catch (const std::exception& e) {
            return ResultJson(MakeErrorResult(std::string("Live editor error: ") + e.what()));
        } catch (...) {
            return ResultJson(MakeErrorResult("Live editor error"));
        }
    }
    return FallbackCall(tool, args);
}

int RunMCPServer() {
#ifdef _WIN32
    auto inHandle = GetStdHandle(STD_INPUT_HANDLE), outHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (inHandle && inHandle != INVALID_HANDLE_VALUE) _dup2(_open_osfhandle(reinterpret_cast<intptr_t>(inHandle), _O_TEXT), 0);
    if (outHandle && outHandle != INVALID_HANDLE_VALUE) _dup2(_open_osfhandle(reinterpret_cast<intptr_t>(outHandle), _O_TEXT), 1);
#endif
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        bool emptyResponse = false;
        std::string response = HandleRpcBody(line, emptyResponse);
        if (!emptyResponse && !response.empty()) {
            std::cout << response << "\n" << std::flush;
        }
    }
    return 0;
}

namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket BadSocket = INVALID_SOCKET;
void closeSocket(Socket s) { if (s != BadSocket) closesocket(s); }
void shutdownSocket(Socket s) { if (s != BadSocket) shutdown(s, SD_SEND); }
#else
using Socket = int;
constexpr Socket BadSocket = -1;
void closeSocket(Socket s) { if (s != BadSocket) close(s); }
void shutdownSocket(Socket s) { if (s != BadSocket) shutdown(s, SHUT_WR); }
#endif

std::atomic<bool> httpRunning{false};
std::atomic<Socket> listenSocket{BadSocket};
std::thread httpThread;

std::string ReadHttpRequest(Socket client, std::string& method, std::string& target) {
    std::string raw;
    char buffer[4096];
    size_t headerEnd = std::string::npos;
    size_t contentLength = 0;
    bool haveLength = false;
    while (true) {
        int n = recv(client, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        raw.append(buffer, (size_t)n);
        if (headerEnd == std::string::npos) {
            headerEnd = raw.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                const std::string headers = raw.substr(0, headerEnd);
                size_t lineEnd = headers.find("\r\n");
                const std::string requestLine = headers.substr(0, lineEnd);
                std::istringstream rs(requestLine);
                std::string version;
                rs >> method >> target >> version;
                std::string lowerHeaders = ToLower(headers);
                size_t pos = lowerHeaders.find("content-length:");
                if (pos != std::string::npos) {
                    const char* start = headers.c_str() + pos + 15;
                    contentLength = (size_t)std::strtoul(start, nullptr, 10);
                    haveLength = true;
                }
            }
        }
        if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + (haveLength ? contentLength : 0))
            break;
    }
    if (headerEnd == std::string::npos) return {};
    return raw.substr(headerEnd + 4, haveLength ? contentLength : std::string::npos);
}

void ServeClient(Socket client) {
    std::string method, target;
    const std::string body = ReadHttpRequest(client, method, target);
    std::string response;
    if (method.empty()) {
        closeSocket(client);
        return;
    }
    if (method == "OPTIONS") {
        response = MakeHttpResponse(204, "", "");
    } else if (method == "GET") {
        if (target.rfind("/mcp", 0) == 0 || target == "/") {
            response = MakeHttpResponse(405, "application/json",
                "{\"jsonrpc\":\"2.0\",\"error\":{\"code\":-32600,\"message\":\"Use POST for Streamable HTTP MCP requests\"},\"id\":null}");
        } else {
            response = MakeHttpResponse(404, "application/json",
                "{\"jsonrpc\":\"2.0\",\"error\":{\"code\":-32600,\"message\":\"Not found\"},\"id\":null}");
        }
    } else if (method == "DELETE") {
        response = MakeHttpResponse(204, "", "");
    } else if (method == "POST") {
        if (!(target.rfind("/mcp", 0) == 0 || target == "/")) {
            response = MakeHttpResponse(404, "application/json",
                "{\"jsonrpc\":\"2.0\",\"error\":{\"code\":-32600,\"message\":\"Not found\"},\"id\":null}");
        } else {
            bool emptyResponse = false;
            std::string rpc = HandleRpcBody(body, emptyResponse);
            if (emptyResponse) response = MakeHttpResponse(202, "", "");
            else response = MakeHttpResponse(200, "application/json", rpc);
        }
    } else {
        response = MakeHttpResponse(405, "application/json",
            "{\"jsonrpc\":\"2.0\",\"error\":{\"code\":-32600,\"message\":\"Method not allowed\"},\"id\":null}");
    }
    size_t sent = 0;
    while (sent < response.size()) {
        int n = send(client, response.data() + sent, (int)std::min<size_t>(response.size() - sent, 65536), 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
    shutdownSocket(client);
    closeSocket(client);
}

}  // namespace

bool StartMCPHttpServer(unsigned short port, std::string& error) {
    if (httpRunning) return true;
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) { error = "Winsock initialization failed"; return false; }
#endif
    Socket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == BadSocket) { error = "Could not create local socket"; return false; }
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(s, 16) != 0) {
        closeSocket(s);
        error = "Could not bind localhost port";
        return false;
    }
    listenSocket = s;
    httpRunning = true;
    httpThread = std::thread([s]() {
        while (httpRunning) {
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(s, &readSet);
            timeval timeout{};
            timeout.tv_sec = 0;
            timeout.tv_usec = 200000;
            const int ready = select((int)s + 1, &readSet, nullptr, nullptr, &timeout);
            if (!httpRunning) break;
            if (ready <= 0) continue;
            Socket client = accept(s, nullptr, nullptr);
            if (client == BadSocket) break;
            ServeClient(client);
        }
    });
    return true;
}

void StopMCPHttpServer() {
    if (!httpRunning.exchange(false)) return;
    auto s = listenSocket.exchange(BadSocket);
    closeSocket(s);
    if (httpThread.joinable()) httpThread.join();
#ifdef _WIN32
    WSACleanup();
#endif
}

bool IsMCPHttpServerRunning() { return httpRunning.load(); }

bool TestMCPHttpServer(unsigned short port, std::string& result) {
    // This diagnostic round-trip uses headless file mode against a scratch VMF.
    // Temporarily detach the live editor handler so the path argument is honored,
    // then restore it before returning.
    MCPToolHandler savedHandler;
    {
        std::lock_guard<std::mutex> lock(gHandlerMutex);
        savedHandler = gToolHandler;
        gToolHandler = nullptr;
    }
    struct HandlerRestore {
        MCPToolHandler handler;
        ~HandlerRestore() {
            std::lock_guard<std::mutex> lock(gHandlerMutex);
            gToolHandler = std::move(handler);
        }
    } restore{std::move(savedHandler)};

    auto path = std::filesystem::temp_directory_path() / "easyhammer_mcp_gui_test.vmf";
    KVDocument doc;
    KVElement world("world", "");
    AddChild(world, "id", "1");
    AddChild(world, "classname", "worldspawn");
    doc.root.push_back(std::move(world));
    KVElement ent("entity", "");
    AddChild(ent, "id", "10");
    AddChild(ent, "classname", "info_player_start");
    AddChild(ent, "origin", "0 0 64");
    doc.root.push_back(std::move(ent));
    if (!::SaveVMF(path, doc)) { result = "Could not create temporary VMF"; return false; }

    auto call = [&](const std::string& body) -> std::string {
        Socket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == BadSocket) return {};
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) { closeSocket(s); return {}; }
        std::string req = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nAccept: application/json, text/event-stream\r\nContent-Length: " +
            std::to_string(body.size()) + "\r\n\r\n" + body;
        send(s, req.data(), (int)req.size(), 0);
        std::string out;
        char b[4096];
        int n;
        while ((n = recv(s, b, sizeof(b), 0)) > 0) out.append(b, (size_t)n);
        closeSocket(s);
        return out;
    };
    const std::string p = path.string();
    std::string escaped;
    for (char c : p) { if (c == '\\' || c == '"') escaped += '\\'; escaped += c; }

    const std::string init = call("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{},\"clientInfo\":{\"name\":\"EasyHammer test\",\"version\":\"1\"}}}");
    const std::string listed = call("{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"tools/list\"}");
    const std::string edited = call("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"set_entity_property\",\"arguments\":{\"path\":\"" + escaped + "\",\"id\":10,\"key\":\"mcp_check\",\"value\":\"launcher_test\"}}}");
    const std::string added = call("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"add_entity\",\"arguments\":{\"path\":\"" + escaped + "\",\"classname\":\"prop_dynamic\",\"origin\":[32,64,96],\"angles\":[0,90,0],\"model\":\"models/props/faith_plate.mdl\"}}}");
    const std::string moved = call("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"move_entity\",\"arguments\":{\"path\":\"" + escaped + "\",\"id\":11,\"delta\":[0,0,16]}}}");
    const std::string read = call("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"list_entities\",\"arguments\":{\"path\":\"" + escaped + "\"}}}");

    KVDocument verify;
    bool ok = init.find("easyhammer") != std::string::npos &&
              listed.find("screenshot") != std::string::npos &&
              edited.find("mcp_check") != std::string::npos &&
              added.find("Entity added") != std::string::npos &&
              moved.find("112") != std::string::npos &&
              read.find("prop_dynamic") != std::string::npos &&
              read.find("count") != std::string::npos &&
              ::LoadVMF(path, verify);
    if (ok) {
        auto list = CollectVMFEntities(verify);
        KVElement* first = nullptr;
        for (auto* e : list.entities) {
            if (const KVElement* cn = FindChild(*e, "classname"); cn && cn->value == "info_player_start") first = e;
        }
        const KVElement* check = first ? FindChild(*first, "mcp_check") : nullptr;
        ok = check && check->value == "launcher_test" && list.entities.size() == 2;
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
    result = ok ? "Passed: MCP endpoint listed tools and added, edited, moved and read VMF entities back."
                : "MCP endpoint edit/add/move/read verification failed";
    return ok;
}
