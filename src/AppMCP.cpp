#include "EasyHammer/App.h"
#include "EasyHammer/Json.h"
#include "EasyHammer/SourceTransform.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using Json = EasyHammerJson::Value;

namespace {

Json MakeTextContent(const std::string& text, bool isError = false) {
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

std::string ErrorResult(const std::string& message) {
    return MakeTextContent("Error: " + message, true).dump();
}

std::string TextResult(const Json& payload) {
    return MakeTextContent(payload.dump(true)).dump();
}

Json Vec3Json(const glm::vec3& v) {
    Json a = Json::ArrayValue();
    a.push_back(v.x); a.push_back(v.y); a.push_back(v.z);
    return a;
}

bool ParseVec3(const Json* v, glm::vec3& out) {
    if (!v) return false;
    if (v->isArray() && v->size() >= 3) {
        out = glm::vec3((float)(*v)[0].asDouble(), (float)(*v)[1].asDouble(), (float)(*v)[2].asDouble());
        return true;
    }
    if (v->isString()) {
        float x = 0, y = 0, z = 0;
        if (std::sscanf(v->asString().c_str(), "%f %f %f", &x, &y, &z) >= 1) {
            out = glm::vec3(x, y, z);
            return true;
        }
    }
    return false;
}

std::string Vec3Text(const glm::vec3& v) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%.2f %.2f %.2f", v.x, v.y, v.z);
    return buf;
}

std::string ValueToString(const Json& v) {
    if (v.isString()) return v.asString();
    if (v.isNumber()) return Json::Number(v.asDouble());
    if (v.isBool()) return v.asBool() ? "1" : "0";
    if (v.isNull()) return {};
    return v.dump();
}

std::string Base64Encode(const unsigned char* data, size_t size) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((size + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < size) {
        const uint32_t v = ((uint32_t)data[i] << 16) | ((uint32_t)data[i + 1] << 8) | data[i + 2];
        out += table[(v >> 18) & 63];
        out += table[(v >> 12) & 63];
        out += table[(v >> 6) & 63];
        out += table[v & 63];
        i += 3;
    }
    if (i < size) {
        uint32_t v = (uint32_t)data[i] << 16;
        if (i + 1 < size) v |= (uint32_t)data[i + 1] << 8;
        out += table[(v >> 18) & 63];
        out += table[(v >> 12) & 63];
        out += (i + 1 < size) ? table[(v >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

void AppendPngBytes(void* context, void* data, int size) {
    if (!context || !data || size <= 0) return;
    auto* out = static_cast<std::string*>(context);
    out->append(static_cast<const char*>(data), (size_t)size);
}

std::string EncodePng(const std::vector<unsigned char>& rgba, int width, int height) {
    std::string png;
    stbi_write_png_to_func(AppendPngBytes, &png, width, height, 4, rgba.data(), width * 4);
    return png;
}

glm::vec3 RotationAxisFromArg(const Json* axisArg, glm::vec3 fallback = glm::vec3(0.f, 0.f, 1.f)) {
    if (!axisArg) return fallback;
    if (axisArg->isString()) {
        std::string s = axisArg->asString();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (!s.empty()) {
            if (s[0] == 'x') return glm::vec3(1, 0, 0);
            if (s[0] == 'y') return glm::vec3(0, 1, 0);
            if (s[0] == 'z') return glm::vec3(0, 0, 1);
            float x = fallback.x, y = fallback.y, z = fallback.z;
            if (std::sscanf(s.c_str(), "%f %f %f", &x, &y, &z) >= 1) return glm::vec3(x, y, z);
        }
    }
    glm::vec3 v = fallback;
    if (ParseVec3(axisArg, v)) return v;
    return fallback;
}

float NormalizeAngle(float angle) {
    angle = std::remainder(angle, 360.f);
    if (angle <= -180.f) angle += 360.f;
    return angle;
}

SourceTransform::Angles NormalizeAngles(SourceTransform::Angles a) {
    a.pitch = NormalizeAngle(a.pitch);
    a.yaw = NormalizeAngle(a.yaw);
    a.roll = NormalizeAngle(a.roll);
    return a;
}

}  // namespace

void App::ProcessMCPRequests() {
    std::deque<std::shared_ptr<MCPPendingRequest>> batch;
    {
        std::lock_guard<std::mutex> lock(mcpQueueMutex_);
        batch.swap(mcpQueue_);
    }
    for (auto& request : batch) {
        std::string response;
        try {
            response = HandleMCPTool(request->tool, request->argsJson);
        } catch (const std::exception& e) {
            response = ErrorResult(std::string("Editor error: ") + e.what());
        } catch (...) {
            response = ErrorResult("Editor error");
        }
        request->promise.set_value(response);
    }
}

std::string App::HandleMCPTool(const std::string& tool, const std::string& argsJson) {
    std::string parseError;
    Json args = Json::parse(argsJson.empty() ? "{}" : argsJson, &parseError);
    if (!parseError.empty() || !args.isObject())
        return ErrorResult("Invalid tool arguments JSON" + (parseError.empty() ? std::string{} : ": " + parseError));

    auto findEntityById = [this](uint32_t id) -> PlacedEntity* {
        for (auto& e : entities_) if (e.id == id) return &e;
        return nullptr;
    };
    auto findEntityByTarget = [this](const std::string& wanted) -> PlacedEntity* {
        if (wanted.empty()) return nullptr;
        for (auto& e : entities_) if (e.targetname == wanted) return &e;
        for (auto& e : entities_) if (!e.targetname.empty() && e.targetname.find(wanted) != std::string::npos) return &e;
        return nullptr;
    };
    auto resolveEntityArg = [&](const Json& obj) -> PlacedEntity* {
        if (const Json* id = obj.find("id"); id && !id->isNull()) {
            if (id->isNumber()) return findEntityById((uint32_t)id->asInt(-1));
            if (id->isString()) {
                char* end = nullptr;
                const unsigned long v = std::strtoul(id->asString().c_str(), &end, 10);
                if (end && *end == '\0' && end != id->asString().c_str()) return findEntityById((uint32_t)v);
            }
        }
        if (const Json* target = obj.find("targetname"); target && target->isString())
            return findEntityByTarget(target->asString());
        if (const Json* index = obj.find("index"); index && index->isNumber()) {
            const long long i = index->asInt(-1);
            if (i >= 0 && i < (long long)entities_.size()) return &entities_[(size_t)i];
        }
        return nullptr;
    };
    auto resolveNamedEntity = [&](const Json* idArg, const Json* nameArg) -> PlacedEntity* {
        if (idArg && !idArg->isNull()) {
            if (idArg->isNumber()) return findEntityById((uint32_t)idArg->asInt(-1));
            if (idArg->isString()) {
                const std::string s = idArg->asString();
                char* end = nullptr;
                const unsigned long v = std::strtoul(s.c_str(), &end, 10);
                if (end && *end == '\0' && end != s.c_str()) {
                    if (auto* e = findEntityById((uint32_t)v)) return e;
                }
                return findEntityByTarget(s);
            }
        }
        if (nameArg && nameArg->isString()) return findEntityByTarget(nameArg->asString());
        return nullptr;
    };
    auto entityAngles = [this](const PlacedEntity& ent) -> SourceTransform::Angles {
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end())
            for (const auto& kv : it->second)
                if (kv.first == "angles") return SourceTransform::ParseAngles(kv.second);
        return {};
    };
    auto angleVec = [](const SourceTransform::Angles& a) {
        return glm::vec3(a.pitch, a.yaw, a.roll);
    };
    auto dumpAngles = [](const SourceTransform::Angles& a) {
        return Vec3Text(glm::vec3(a.pitch, a.yaw, a.roll));
    };
    auto getKV = [this](uint32_t id, const std::string& key) -> std::string {
        if (auto it = entityKeyValues_.find(id); it != entityKeyValues_.end())
            for (const auto& kv : it->second) if (kv.first == key) return kv.second;
        return {};
    };
    auto setKV = [this](uint32_t id, const std::string& key, const std::string& value) {
        auto& kvs = entityKeyValues_[id];
        for (auto& kv : kvs) if (kv.first == key) { kv.second = value; return; }
        kvs.emplace_back(key, value);
    };
    auto removeKV = [this](uint32_t id, const std::string& key) -> bool {
        auto it = entityKeyValues_.find(id);
        if (it == entityKeyValues_.end()) return false;
        auto& kvs = it->second;
        for (auto k = kvs.begin(); k != kvs.end(); ++k) {
            if (k->first == key) { kvs.erase(k); return true; }
        }
        return false;
    };
    auto ensureBaseKV = [&](PlacedEntity& ent) {
        setKV(ent.id, "classname", ent.className);
        if (!ent.targetname.empty()) setKV(ent.id, "targetname", ent.targetname);
        setKV(ent.id, "origin", Vec3Text(ent.origin));
        if (getKV(ent.id, "angles").empty()) setKV(ent.id, "angles", "0 0 0");
    };
    auto entityBounds = [&](const PlacedEntity& ent, const SourceTransform::Angles& angles) {
        const AABB local = EntityLocalBounds(ent);
        const glm::mat4 transform = SourceTransform::EntityWorldTransform(ent.origin, angles);
        AABB world;
        for (const auto& corner : local.Corners())
            world.AddPoint(glm::vec3(transform * glm::vec4(corner, 1.f)));
        for (const auto& solid : ent.solids) {
            const AABB b = solid.ComputeBounds();
            if (!b.IsEmpty()) { world.AddPoint(b.min); world.AddPoint(b.max); }
        }
        return world;
    };
    auto propertiesObject = [&](const PlacedEntity& ent) {
        Json props = Json::ObjectValue();
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end())
            for (const auto& [key, value] : it->second) props[key] = value;
        props["classname"] = ent.className;
        props["targetname"] = ent.targetname;
        props["origin"] = Vec3Text(ent.origin);
        props["angles"] = dumpAngles(entityAngles(ent));
        return props;
    };
    auto connectionsArray = [&](uint32_t entityId) {
        Json links = Json::ArrayValue();
        const auto& all = entityIO_.links();
        for (size_t i = 0; i < all.size(); ++i) {
            const auto& link = all[i];
            if (link.srcEntityId != entityId) continue;
            Json item = Json::ObjectValue();
            item["index"] = (long long)i;
            item["output"] = link.srcOutput;
            item["target_id"] = (long long)link.dstEntityId;
            std::string targetName = link.externalTarget;
            for (const auto& e : entities_) if (e.id == link.dstEntityId) targetName = e.targetname;
            item["targetname"] = targetName;
            item["input"] = link.dstInput;
            item["parameter"] = link.parameter;
            item["delay"] = link.delay;
            item["times_to_fire"] = (long long)link.timesToFire;
            item["enabled"] = link.enabled;
            links.push_back(std::move(item));
        }
        return links;
    };
    auto entityJson = [&](const PlacedEntity& ent, bool includeProperties) {
        Json out = Json::ObjectValue();
        out["id"] = (long long)ent.id;
        out["classname"] = ent.className;
        out["targetname"] = ent.targetname;
        out["origin"] = Vec3Json(ent.origin);
        const auto angles = entityAngles(ent);
        out["angles"] = Vec3Json(angleVec(angles));
        const std::string model = ResolveEntityModel(ent);
        if (!model.empty()) out["model"] = model;
        if (const std::string rawModel = getKV(ent.id, "model"); !rawModel.empty()) out["model_keyvalue"] = rawModel;
        out["selected"] = selection_.IsSelected(ent.id);
        const AABB bounds = entityBounds(ent, angles);
        if (!bounds.IsEmpty()) {
            Json b = Json::ObjectValue();
            b["min"] = Vec3Json(bounds.min);
            b["max"] = Vec3Json(bounds.max);
            b["center"] = Vec3Json(bounds.Center());
            b["size"] = Vec3Json(bounds.Size());
            out["bounds"] = std::move(b);
        }
        if (!ent.solids.empty()) out["solid_count"] = (long long)ent.solids.size();
        if (includeProperties) {
            out["properties"] = propertiesObject(ent);
            out["connections"] = connectionsArray(ent.id);
        }
        return out;
    };
    auto brushJson = [&](const Brush& brush, bool withPlanes) {
        Json out = Json::ObjectValue();
        out["id"] = (long long)brush.id;
        out["selected"] = selection_.IsSelected(brush.id);
        const AABB bounds = brush.ComputeBounds();
        if (!bounds.IsEmpty()) {
            out["center"] = Vec3Json(bounds.Center());
            out["min"] = Vec3Json(bounds.min);
            out["max"] = Vec3Json(bounds.max);
            out["size"] = Vec3Json(bounds.Size());
        }
        Json mats = Json::ArrayValue();
        for (const auto& mat : brush.faceTextures) mats.push_back(mat);
        out["materials"] = std::move(mats);
        if (withPlanes) {
            Json planes = Json::ArrayValue();
            for (const auto& plane : brush.planes) {
                Json p = Json::ObjectValue();
                p["normal"] = Vec3Json(plane.normal);
                p["dist"] = plane.dist;
                planes.push_back(std::move(p));
            }
            out["planes"] = std::move(planes);
        }
        return out;
    };
    auto selectedEntityIds = [this]() {
        Json ids = Json::ArrayValue();
        for (const auto& e : entities_) if (selection_.IsSelected(e.id)) ids.push_back((long long)e.id);
        return ids;
    };
    auto selectedBrushIds = [this]() {
        Json ids = Json::ArrayValue();
        for (const auto& b : brushes_) if (selection_.IsSelected(b.id)) ids.push_back((long long)b.id);
        return ids;
    };
    auto cameraJson = [](Viewport* vp) {
        Json out = Json::ObjectValue();
        if (!vp) return out;
        out["eye"] = Vec3Json(vp->eye);
        out["target"] = Vec3Json(vp->target);
        out["fov"] = vp->fov;
        out["ortho_size"] = vp->orthoSize;
        out["pan"] = Vec3Json(glm::vec3(vp->pan.x, vp->pan.y, 0.f));
        out["yaw"] = vp->yaw;
        out["pitch"] = vp->pitch;
        return out;
    };
    auto viewportForName = [this](const std::string& view) -> Viewport* {
        std::string v = view;
        std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (v == "top" || v == "topxy" || v == "top_xy" || v == "xy") return vpTop_.get();
        if (v == "front" || v == "frontyz" || v == "front_yz" || v == "yz") return vpFront_.get();
        if (v == "side" || v == "sidexz" || v == "side_xz" || v == "xz") return vpSide_.get();
        return vp3D_.get();
    };
    auto setEntityAngles = [&](PlacedEntity& ent, SourceTransform::Angles angles) {
        angles = NormalizeAngles(angles);
        setKV(ent.id, "angles", dumpAngles(angles));
        if (!ent.targetname.empty()) setKV(ent.id, "targetname", ent.targetname);
        setKV(ent.id, "origin", Vec3Text(ent.origin));
    };

    try {
        if (tool == "get_map_info" || tool == "inspect_map") {
            Json out = Json::ObjectValue();
            out["map_path"] = currentMapPath_.string();
            out["map_name"] = currentMapPath_.filename().string();
            out["entities"] = (long long)entities_.size();
            out["brushes"] = (long long)brushes_.size();
            out["connections"] = (long long)entityIO_.links().size();
            out["selected_entities"] = selectedEntityIds();
            out["selected_brushes"] = selectedBrushIds();
            out["editor_mode"] = editorMode_ == EditorMode::Beginner ? "Beginner" : "Advanced";
            out["map_status"] = mapStatus_;
            out["portal2_path"] = portal2Dir_.string();
            out["fgd_loaded"] = fgdLoaded_;
            out["fgd_classes"] = (long long)fgdDoc_.entities.size();
            out["textures_loaded"] = texturesLoaded_;
            out["vpk_open"] = vpkMount_.IsOpen();
            out["can_undo"] = undoStack_.CanUndo();
            out["can_redo"] = undoStack_.CanRedo();
            out["camera_3d"] = cameraJson(vp3D_.get());
            out["camera_top"] = cameraJson(vpTop_.get());
            out["camera_front"] = cameraJson(vpFront_.get());
            out["camera_side"] = cameraJson(vpSide_.get());
            return TextResult(out);
        }
        if (tool == "list_entities") {
            const Json* classFilter = args.find("classname");
            const Json* targetFilter = args.find("targetname");
            const Json* query = args.find("query");
            std::string q = query && query->isString() ? query->asString() : std::string{};
            std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            const bool includeProps = args.find("include_properties") && args["include_properties"].asBool();
            const int limit = args.find("limit") ? (int)args["limit"].asInt(500) : 500;
            glm::vec3 nearPoint(0.f);
            const bool hasNear = ParseVec3(args.find("near"), nearPoint);
            const float radius = args.find("radius") ? (float)args["radius"].asDouble(512.0) : 512.f;
            Json list = Json::ArrayValue();
            for (const auto& ent : entities_) {
                if ((int)list.size() >= limit) break;
                if (classFilter && classFilter->isString() && ent.className != classFilter->asString()) continue;
                if (targetFilter && targetFilter->isString() && ent.targetname.find(targetFilter->asString()) == std::string::npos) continue;
                if (!q.empty()) {
                    std::string hay = ent.className + " " + ent.targetname + " " + ResolveEntityModel(ent);
                    std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                    if (hay.find(q) == std::string::npos) continue;
                }
                if (hasNear && glm::distance(ent.origin, nearPoint) > radius) continue;
                list.push_back(entityJson(ent, includeProps));
            }
            Json out = Json::ObjectValue();
            out["count"] = (long long)list.size();
            out["total_entities"] = (long long)entities_.size();
            out["entities"] = std::move(list);
            return TextResult(out);
        }
        if (tool == "get_entity") {
            PlacedEntity* ent = resolveEntityArg(args);
            if (!ent) return ErrorResult("entity not found (provide id, targetname or index)");
            return TextResult(entityJson(*ent, true));
        }
        if (tool == "get_selection") {
            Json out = Json::ObjectValue();
            out["selected_entities"] = selectedEntityIds();
            out["selected_brushes"] = selectedBrushIds();
            Json entities = Json::ArrayValue();
            for (const auto& e : entities_) if (selection_.IsSelected(e.id)) entities.push_back(entityJson(e, false));
            out["entities"] = std::move(entities);
            return TextResult(out);
        }
        if (tool == "list_brushes") {
            Json list = Json::ArrayValue();
            for (const auto& b : brushes_) list.push_back(brushJson(b, false));
            Json out = Json::ObjectValue();
            out["count"] = (long long)list.size();
            out["brushes"] = std::move(list);
            return TextResult(out);
        }
        if (tool == "get_brush") {
            const Json* idArg = args.find("brush_id");
            if (!idArg) idArg = args.find("id");
            if (!idArg) return ErrorResult("brush_id required");
            const uint32_t id = (uint32_t)idArg->asInt(-1);
            for (const auto& b : brushes_) if (b.id == id) return TextResult(brushJson(b, true));
            return ErrorResult("brush not found");
        }
        if (tool == "set_entity_property" || tool == "set_entity_properties" ||
            tool == "delete_entity_property" || tool == "set_entity_class" || tool == "move_entity" ||
            tool == "set_entity_angles" || tool == "rotate_entity") {
            PlacedEntity* ent = resolveEntityArg(args);
            if (!ent) return ErrorResult("entity not found (provide id, targetname or index)");
            const uint32_t id = ent->id;
            auto refreshPointers = [&]() { ent = findEntityById(id); };

            auto applySet = [&](const std::string& key, const Json& value) -> std::string {
                if (key == "id" || key.empty()) return {};
                if (key == "classname") {
                    if (!value.isString() || value.asString().empty()) return "classname must be a non-empty string";
                    const std::string newClass = value.asString();
                    if (newClass != ent->className) ChangeEntityClass(id, newClass);
                    refreshPointers();
                    if (!ent) return "entity disappeared";
                    setKV(id, "classname", ent->className);
                    return {};
                }
                if (key == "targetname") {
                    ent->targetname = ValueToString(value);
                    setKV(id, "targetname", ent->targetname);
                    return {};
                }
                if (key == "origin") {
                    glm::vec3 pos = ent->origin;
                    if (!ParseVec3(&value, pos)) return "origin must be [x,y,z] or 'x y z'";
                    MoveEntityTo(id, pos);
                    refreshPointers();
                    return {};
                }
                if (key == "angles") {
                    SourceTransform::Angles angles = entityAngles(*ent);
                    if (value.isArray() && value.size() >= 3) {
                        angles.pitch = (float)value[0].asDouble();
                        angles.yaw = (float)value[1].asDouble();
                        angles.roll = (float)value[2].asDouble();
                    } else if (value.isString()) {
                        angles = SourceTransform::ParseAngles(value.asString());
                    } else return "angles must be [pitch,yaw,roll] or 'pitch yaw roll'";
                    setEntityAngles(*ent, angles);
                    return {};
                }
                setKV(id, key, ValueToString(value));
                return {};
            };

            if (tool == "set_entity_property") {
                const Json* keyArg = args.find("key");
                if (!keyArg || !keyArg->isString() || keyArg->asString().empty())
                    return ErrorResult("key required");
                const Json* valueArg = args.find("value");
                const Json value = valueArg ? *valueArg : Json("");
                const std::string err = applySet(keyArg->asString(), value);
                if (!err.empty()) return ErrorResult(err);
            } else if (tool == "set_entity_properties") {
                const Json* props = args.find("properties");
                if (!props || !props->isObject()) return ErrorResult("properties object required");
                for (const auto& [key, value] : props->object()) {
                    if (value.isNull()) {
                        if (key == "id" || key == "classname" || key == "origin") continue;
                        if (key == "targetname") { ent->targetname.clear(); removeKV(id, "targetname"); }
                        else if (key == "angles") { setKV(id, "angles", "0 0 0"); }
                        else removeKV(id, key);
                        continue;
                    }
                    const std::string err = applySet(key, value);
                    if (!err.empty()) return ErrorResult(err);
                    refreshPointers();
                    if (!ent) return ErrorResult("entity disappeared");
                }
            } else if (tool == "delete_entity_property") {
                const Json* keyArg = args.find("key");
                if (!keyArg || !keyArg->isString() || keyArg->asString().empty())
                    return ErrorResult("key required");
                const std::string key = keyArg->asString();
                if (key == "id" || key == "classname") return ErrorResult("cannot delete " + key);
                if (key == "targetname") { ent->targetname.clear(); removeKV(id, key); }
                else if (key == "angles") { setKV(id, "angles", "0 0 0"); }
                else if (key == "origin") { /* origin is always required */ }
                else removeKV(id, key);
            } else if (tool == "set_entity_class") {
                const Json* cn = args.find("classname");
                if (!cn || !cn->isString() || cn->asString().empty())
                    return ErrorResult("classname required");
                if (cn->asString() != ent->className) {
                    ChangeEntityClass(id, cn->asString());
                    refreshPointers();
                }
                if (ent) setKV(id, "classname", ent->className);
            } else if (tool == "move_entity") {
                glm::vec3 target = ent->origin;
                bool moved = false;
                if (const Json* delta = args.find("delta"); delta && delta->isArray()) {
                    glm::vec3 d(0.f);
                    if (!ParseVec3(delta, d)) return ErrorResult("delta must be [dx,dy,dz]");
                    target = ent->origin + d;
                    moved = true;
                } else if (const Json* origin = args.find("origin"); origin && origin->isArray()) {
                    if (!ParseVec3(origin, target)) return ErrorResult("origin must be [x,y,z]");
                    moved = true;
                }
                if (!moved) return ErrorResult("origin or delta array required");
                MoveEntityTo(id, target);
            } else if (tool == "set_entity_angles") {
                SourceTransform::Angles angles = entityAngles(*ent);
                if (const Json* a = args.find("angles")) {
                    if (a->isArray() && a->size() >= 3) {
                        angles.pitch = (float)(*a)[0].asDouble();
                        angles.yaw = (float)(*a)[1].asDouble();
                        angles.roll = (float)(*a)[2].asDouble();
                    } else if (a->isString()) angles = SourceTransform::ParseAngles(a->asString());
                    else return ErrorResult("angles must be [pitch,yaw,roll] or 'pitch yaw roll'");
                } else if (args.contains("pitch") || args.contains("yaw") || args.contains("roll")) {
                    angles.pitch = (float)args["pitch"].asDouble(angles.pitch);
                    angles.yaw = (float)args["yaw"].asDouble(angles.yaw);
                    angles.roll = (float)args["roll"].asDouble(angles.roll);
                } else return ErrorResult("angles array required");
                setEntityAngles(*ent, angles);
            } else if (tool == "rotate_entity") {
                if (!args.contains("angle")) return ErrorResult("angle required");
                const float angle = (float)args["angle"].asDouble(0.0);
                glm::vec3 axis = RotationAxisFromArg(args.find("axis"));
                if (glm::length(axis) < 1e-6f) axis = glm::vec3(0, 0, 1);
                axis = glm::normalize(axis);
                const bool hasPivot = args.find("pivot") && args.find("pivot")->isArray();
                const bool cardinal = (std::abs(axis.x) > 0.999f || std::abs(axis.y) > 0.999f || std::abs(axis.z) > 0.999f);
                if (cardinal && !hasPivot) {
                    GizmoAxis gizmoAxis = std::abs(axis.x) > 0.999f ? GizmoAxis::X :
                                          std::abs(axis.y) > 0.999f ? GizmoAxis::Y : GizmoAxis::Z;
                    RotateEntity(id, gizmoAxis, angle);
                    refreshPointers();
                } else {
                    SourceTransform::Angles cur = entityAngles(*ent);
                    const glm::mat4 current = SourceTransform::AnglesToMatrix(cur);
                    const glm::mat4 rotated = glm::rotate(glm::mat4(1.f), glm::radians(angle), axis) * current;
                    const glm::vec3 decomposed = SourceTransform::MatrixToAngles(rotated);
                    setEntityAngles(*ent, SourceTransform::Angles{ decomposed.x, decomposed.y, decomposed.z });
                    if (hasPivot) {
                        glm::vec3 pivot(0.f);
                        ParseVec3(args.find("pivot"), pivot);
                        const glm::mat4 orbit = glm::rotate(glm::mat4(1.f), glm::radians(angle), axis);
                        const glm::vec3 newOrigin = pivot + glm::vec3(orbit * glm::vec4(ent->origin - pivot, 1.f));
                        MoveEntityTo(id, newOrigin);
                    }
                }
            }
            refreshPointers();
            if (!ent) return ErrorResult("entity not found");
            Json out = entityJson(*ent, true);
            out["ok"] = true;
            return TextResult(out);
        }
        if (tool == "add_entity") {
            const Json* cn = args.find("classname");
            if (!cn || !cn->isString() || cn->asString().empty()) return ErrorResult("classname required");
            const std::string classname = cn->asString();
            glm::vec3 origin(0.f);
            if (const Json* originArg = args.find("origin"); originArg && !ParseVec3(originArg, origin))
                return ErrorResult("origin must be [x,y,z]");
            SourceTransform::Angles angles;
            if (const Json* angleArg = args.find("angles")) {
                if (angleArg->isArray() && angleArg->size() >= 3) {
                    angles.pitch = (float)(*angleArg)[0].asDouble();
                    angles.yaw = (float)(*angleArg)[1].asDouble();
                    angles.roll = (float)(*angleArg)[2].asDouble();
                } else if (angleArg->isString()) angles = SourceTransform::ParseAngles(angleArg->asString());
                else return ErrorResult("angles must be [pitch,yaw,roll] or 'pitch yaw roll'");
            }
            uint32_t requestedId = 0;
            if (const Json* idArg = args.find("id"); idArg && !idArg->isNull()) {
                const long long wanted = idArg->asInt(0);
                if (wanted <= 0) return ErrorResult("id must be positive");
                if (findEntityById((uint32_t)wanted)) return ErrorResult("entity id already in use");
                requestedId = (uint32_t)wanted;
            }
            const uint32_t newId = AddEntity(origin, classname);
            PlacedEntity* added = findEntityById(newId);
            if (!added) return ErrorResult("failed to create entity");
            if (requestedId != 0 && requestedId != newId) {
                const uint32_t oldId = newId;
                added->id = requestedId;
                auto nodes = entityKeyValues_.extract(oldId);
                if (!nodes.empty()) { nodes.key() = requestedId; entityKeyValues_.insert(std::move(nodes)); }
                entities_.erase(std::remove_if(entities_.begin(), entities_.end(), [oldId](const PlacedEntity& e) { return e.id == oldId; }), entities_.end());
                entityIO_.RemapEntityId(oldId, requestedId);
                selection_.Deselect(oldId);
                selection_.Select(requestedId);
                selectedEntityId_ = requestedId;
                added = findEntityById(requestedId);
                if (!added) return ErrorResult("failed to create entity");
            }
            if (const Json* target = args.find("targetname"); target && target->isString())
                added->targetname = target->asString();
            ensureBaseKV(*added);
            if (!added->targetname.empty()) setKV(added->id, "targetname", added->targetname);
            setEntityAngles(*added, angles);
            if (const Json* model = args.find("model"); model && model->isString())
                setKV(added->id, "model", model->asString());
            if (const Json* props = args.find("properties"); props && props->isObject()) {
                for (const auto& [key, value] : props->object()) {
                    if (value.isNull()) continue;
                    if (key == "classname" || key == "id" || key == "origin" || key == "angles" || key == "targetname") continue;
                    setKV(added->id, key, ValueToString(value));
                }
            }
            if (!added->targetname.empty()) setKV(added->id, "targetname", added->targetname);
            Json out = entityJson(*added, true);
            out["ok"] = true;
            return TextResult(out);
        }
        if (tool == "delete_entity") {
            PlacedEntity* ent = resolveEntityArg(args);
            if (!ent) return ErrorResult("entity not found");
            const uint32_t id = ent->id;
            RemoveEntity(id);
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["deleted_id"] = (long long)id;
            out["remaining_entities"] = (long long)entities_.size();
            return TextResult(out);
        }
        if (tool == "select_entities" || tool == "select_entity") {
            const bool clearFirst = args.find("clear_first") ? args["clear_first"].asBool(true) : true;
            if (clearFirst) { selection_.Clear(); selectedEntityId_ = 0; selectedBrushId_ = 0; }
            std::vector<uint32_t> selected;
            if (const Json* ids = args.find("ids"); ids && ids->isArray()) {
                for (const auto& v : ids->array()) {
                    uint32_t id = (uint32_t)v.asInt(0);
                    if (v.isString()) {
                        if (auto* e = findEntityByTarget(v.asString())) id = e->id;
                    }
                    if (findEntityById(id)) { selection_.Select(id); selected.push_back(id); }
                }
            }
            if (const Json* names = args.find("targetnames"); names && names->isArray()) {
                for (const auto& v : names->array()) {
                    if (auto* e = findEntityByTarget(v.asString())) {
                        selection_.Select(e->id);
                        selected.push_back(e->id);
                    }
                }
            }
            if (const Json* idArg = args.find("id"); idArg && !idArg->isNull()) {
                if (auto* e = resolveNamedEntity(idArg, args.find("targetname"))) {
                    selection_.Select(e->id);
                    selected.push_back(e->id);
                }
            } else if (const Json* targetArg = args.find("targetname"); targetArg && targetArg->isString()) {
                if (auto* e = findEntityByTarget(targetArg->asString())) {
                    selection_.Select(e->id);
                    selected.push_back(e->id);
                }
            }
            if (!selected.empty()) selectedEntityId_ = selected.back();
            Json out = Json::ObjectValue();
            out["selected_entities"] = selectedEntityIds();
            out["selected_brushes"] = selectedBrushIds();
            return TextResult(out);
        }
        if (tool == "clear_selection") {
            selection_.Clear();
            selectedEntityId_ = 0;
            selectedBrushId_ = 0;
            return TextResult(Json::ObjectValue());
        }
        if (tool == "create_brush") {
            glm::vec3 minP, maxP;
            if (!ParseVec3(args.find("min"), minP) || !ParseVec3(args.find("max"), maxP))
                return ErrorResult("min and max arrays required");
            if (glm::any(glm::lessThanEqual(glm::abs(maxP - minP), glm::vec3(0.01f))))
                return ErrorResult("brush min/max must be distinct corners");
            const std::string material = args.find("material") && args["material"].isString()
                ? args["material"].asString() : DefaultMaterial();
            const uint32_t expectedId = nextBrushId_;
            CreateBoxBrush(minP, maxP, material);
            Brush* created = nullptr;
            for (auto& b : brushes_) if (b.id == expectedId) created = &b;
            if (!created) created = brushes_.empty() ? nullptr : &brushes_.back();
            if (!created) return ErrorResult("failed to create brush");
            Json out = brushJson(*created, false);
            out["ok"] = true;
            return TextResult(out);
        }
        if (tool == "delete_brush") {
            const Json* idArg = args.find("id");
            if (!idArg) return ErrorResult("id required");
            const uint32_t id = (uint32_t)idArg->asInt(-1);
            for (auto it = brushes_.begin(); it != brushes_.end(); ++it) {
                if (it->id != id) continue;
                brushes_.erase(it);
                selection_.Deselect(id);
                if (selectedBrushId_ == id) selectedBrushId_ = 0;
                Json out = Json::ObjectValue();
                out["ok"] = true;
                out["deleted_brush_id"] = (long long)id;
                return TextResult(out);
            }
            return ErrorResult("brush not found");
        }
        if (tool == "set_brush_material") {
            const Json* idArg = args.find("id");
            const Json* matArg = args.find("material");
            if (!idArg || !matArg || !matArg->isString() || matArg->asString().empty())
                return ErrorResult("id and material required");
            const uint32_t id = (uint32_t)idArg->asInt(-1);
            for (auto& b : brushes_) {
                if (b.id != id) continue;
                const std::string material = matArg->asString();
                if (const Json* face = args.find("face"); face && face->isNumber()) {
                    const long long index = face->asInt(-1);
                    if (index < 0 || index >= (long long)b.planes.size())
                        return ErrorResult("face index out of range (0-" + std::to_string(b.planes.size() ? b.planes.size() - 1 : 0) + ")");
                    if (b.faceTextures.size() < b.planes.size()) b.faceTextures.resize(b.planes.size());
                    b.faceTextures[(size_t)index] = material;
                } else {
                    b.faceTextures.assign(b.planes.size(), material);
                }
                Json out = brushJson(b, false);
                out["ok"] = true;
                return TextResult(out);
            }
            return ErrorResult("brush not found");
        }
        if (tool == "move_brush") {
            const Json* idArg = args.find("id");
            if (!idArg) return ErrorResult("id required");
            const uint32_t id = (uint32_t)idArg->asInt(-1);
            for (auto& b : brushes_) {
                if (b.id != id) continue;
                const AABB bounds = b.ComputeBounds();
                if (bounds.IsEmpty()) return ErrorResult("brush has no bounds");
                glm::vec3 target = bounds.Center();
                if (const Json* delta = args.find("delta"); delta && delta->isArray()) {
                    glm::vec3 d(0.f);
                    if (!ParseVec3(delta, d)) return ErrorResult("delta must be [dx,dy,dz]");
                    target += d;
                } else if (const Json* center = args.find("center"); center && center->isArray()) {
                    if (!ParseVec3(center, target)) return ErrorResult("center must be [x,y,z]");
                } else return ErrorResult("center or delta array required");
                const glm::vec3 move = target - bounds.Center();
                for (auto& plane : b.planes) plane.dist += glm::dot(plane.normal, move);
                Json out = brushJson(b, false);
                out["ok"] = true;
                return TextResult(out);
            }
            return ErrorResult("brush not found");
        }
        if (tool == "rotate_brush") {
            const Json* idArg = args.find("id");
            if (!idArg || !args.contains("angle")) return ErrorResult("id and angle required");
            const uint32_t id = (uint32_t)idArg->asInt(-1);
            const float angle = (float)args["angle"].asDouble(0.0);
            glm::vec3 axis = RotationAxisFromArg(args.find("axis"));
            if (glm::length(axis) < 1e-6f) axis = glm::vec3(0, 0, 1);
            axis = glm::normalize(axis);
            for (auto& b : brushes_) {
                if (b.id != id) continue;
                const AABB bounds = b.ComputeBounds();
                if (bounds.IsEmpty()) return ErrorResult("brush has no bounds");
                glm::vec3 pivot = bounds.Center();
                if (args.find("pivot") && args.find("pivot")->isArray()) ParseVec3(args.find("pivot"), pivot);
                const glm::mat4 rotation = glm::rotate(glm::mat4(1.f), glm::radians(angle), axis);
                const glm::mat3 r(rotation);
                for (auto& plane : b.planes) {
                    const glm::vec3 n = glm::normalize(r * plane.normal);
                    const glm::vec3 pOnPlane = pivot - plane.normal * plane.Evaluate(pivot);
                    const glm::vec3 pRot = pivot + r * (pOnPlane - pivot);
                    plane.normal = n;
                    plane.dist = glm::dot(n, pRot);
                }
                Json out = brushJson(b, false);
                out["ok"] = true;
                return TextResult(out);
            }
            return ErrorResult("brush not found");
        }
        if (tool == "list_connections") {
            Json links = Json::ArrayValue();
            const auto& all = entityIO_.links();
            for (size_t i = 0; i < all.size(); ++i) {
                const auto& link = all[i];
                Json item = Json::ObjectValue();
                item["index"] = (long long)i;
                item["source_id"] = (long long)link.srcEntityId;
                item["target_id"] = (long long)link.dstEntityId;
                for (const auto& e : entities_) {
                    if (e.id == link.srcEntityId) item["source"] = e.targetname;
                    if (e.id == link.dstEntityId) item["target"] = e.targetname;
                }
                if (!link.externalTarget.empty() && !item.contains("target")) item["target"] = link.externalTarget;
                item["output"] = link.srcOutput;
                item["input"] = link.dstInput;
                item["parameter"] = link.parameter;
                item["delay"] = link.delay;
                item["times_to_fire"] = (long long)link.timesToFire;
                item["enabled"] = link.enabled;
                links.push_back(std::move(item));
            }
            Json out = Json::ObjectValue();
            out["count"] = (long long)links.size();
            out["connections"] = std::move(links);
            return TextResult(out);
        }
        if (tool == "add_connection") {
            auto* src = resolveNamedEntity(args.find("source_id"), args.find("source"));
            auto* dst = resolveNamedEntity(args.find("target_id"), args.find("target"));
            if (!src) return ErrorResult("source entity not found");
            if (!dst) return ErrorResult("target entity not found");
            const Json* output = args.find("output");
            const Json* input = args.find("input");
            if (!output || !output->isString() || !input || !input->isString())
                return ErrorResult("output and input required");
            IOLink link;
            link.srcEntityId = src->id;
            link.dstEntityId = dst->id;
            link.srcOutput = output->asString();
            link.dstInput = input->asString();
            if (const Json* p = args.find("parameter"); p && !p->isNull()) link.parameter = ValueToString(*p);
            if (const Json* d = args.find("delay"); d && !d->isNull()) link.delay = (float)d->asDouble(0.0);
            if (const Json* t = args.find("times_to_fire"); t && !t->isNull()) link.timesToFire = (int)t->asInt(-1);
            entityIO_.AddLink(link);
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["connection_count"] = (long long)entityIO_.links().size();
            return TextResult(out);
        }
        if (tool == "remove_connection") {
            const Json* indexArg = args.find("index");
            if (!indexArg || !indexArg->isNumber()) return ErrorResult("index required");
            const long long index = indexArg->asInt(-1);
            if (index < 0 || index >= (long long)entityIO_.links().size())
                return ErrorResult("connection index out of range");
            entityIO_.RemoveLink((size_t)index);
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["connection_count"] = (long long)entityIO_.links().size();
            return TextResult(out);
        }
        if (tool == "list_entity_classes") {
            std::string filter = args.find("filter") && args.find("filter")->isString() ? args.find("filter")->asString() : std::string{};
            std::transform(filter.begin(), filter.end(), filter.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            const int limit = args.find("limit") ? (int)args["limit"].asInt(200) : 200;
            Json classes = Json::ArrayValue();
            for (const auto& e : fgdDoc_.entities) {
                if ((int)classes.size() >= limit) break;
                std::string hay = e.classType + " " + e.description;
                std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                if (!filter.empty() && hay.find(filter) == std::string::npos) continue;
                Json item = Json::ObjectValue();
                item["classname"] = e.classType;
                item["description"] = e.description;
                classes.push_back(std::move(item));
            }
            Json out = Json::ObjectValue();
            out["fgd_loaded"] = fgdLoaded_;
            out["portal2_path"] = portal2Dir_.string();
            out["count"] = (long long)classes.size();
            out["classes"] = std::move(classes);
            return TextResult(out);
        }
        if (tool == "get_entity_class") {
            const Json* cn = args.find("classname");
            if (!cn || !cn->isString() || cn->asString().empty()) return ErrorResult("classname required");
            const FGDEntity* fgd = FindEntity(fgdDoc_, cn->asString());
            if (!fgd) return ErrorResult("class not found in loaded FGD (is Portal 2 FGD loaded?)");
            Json out = Json::ObjectValue();
            out["classname"] = fgd->classType;
            out["description"] = fgd->description;
            Json baseProps = Json::ObjectValue();
            for (const auto& [key, value] : fgd->classProperties) baseProps[key] = value;
            out["class_properties"] = std::move(baseProps);
            Json fields = Json::ArrayValue();
            for (const auto& f : fgd->fields) {
                Json item = Json::ObjectValue();
                item["name"] = f.name;
                item["type"] = f.valueType;
                item["display_name"] = f.displayName;
                item["default"] = f.defaultValue;
                item["description"] = f.description;
                item["readonly"] = f.readonly;
                fields.push_back(std::move(item));
            }
            out["fields"] = std::move(fields);
            Json flags = Json::ArrayValue();
            for (const auto& group : fgd->flagGroups) {
                Json g = Json::ObjectValue();
                g["name"] = group.name;
                g["display_name"] = group.displayName;
                Json entries = Json::ArrayValue();
                for (const auto& flag : group.flags) {
                    Json item = Json::ObjectValue();
                    item["value"] = (long long)flag.value;
                    item["name"] = flag.displayName;
                    item["description"] = flag.description;
                    item["default"] = flag.enabledByDefault;
                    entries.push_back(std::move(item));
                }
                g["flags"] = std::move(entries);
                flags.push_back(std::move(g));
            }
            out["spawnflags"] = std::move(flags);
            Json inputs = Json::ArrayValue();
            for (const auto& io : fgd->inputs) {
                Json item = Json::ObjectValue();
                item["name"] = io.name; item["type"] = io.valueType; item["description"] = io.description;
                inputs.push_back(std::move(item));
            }
            out["inputs"] = std::move(inputs);
            Json outputs = Json::ArrayValue();
            for (const auto& io : fgd->outputs) {
                Json item = Json::ObjectValue();
                item["name"] = io.name; item["type"] = io.valueType; item["description"] = io.description;
                outputs.push_back(std::move(item));
            }
            out["outputs"] = std::move(outputs);
            return TextResult(out);
        }
        if (tool == "set_camera") {
            const std::string view = args.find("view") && args.find("view")->isString()
                ? args.find("view")->asString() : "3d";
            Viewport* vp = viewportForName(view);
            if (!vp) return ErrorResult("viewport not initialized");
            if (vp->type() == Viewport::Type::Perspective3D) {
                if (const Json* eye = args.find("eye"); eye && eye->isArray()) {
                    glm::vec3 v;
                    if (!ParseVec3(eye, v)) return ErrorResult("eye must be [x,y,z]");
                    vp->eye = v;
                }
                if (const Json* target = args.find("target"); target && target->isArray()) {
                    glm::vec3 v;
                    if (!ParseVec3(target, v)) return ErrorResult("target must be [x,y,z]");
                    vp->target = v;
                }
                if (args.find("fov")) vp->fov = std::clamp((float)args["fov"].asDouble(vp->fov), 15.f, 120.f);
                const glm::vec3 fwd = vp->target - vp->eye;
                if (glm::length(fwd) > 1e-4f) {
                    const glm::vec3 n = glm::normalize(fwd);
                    vp->yaw = glm::degrees(std::atan2(n.y, n.x));
                    vp->pitch = glm::degrees(std::asin(std::clamp(n.z, -1.f, 1.f)));
                }
            } else {
                if (const Json* pan = args.find("pan"); pan && pan->isArray() && pan->size() >= 2)
                    vp->pan = glm::vec2((float)(*pan)[0].asDouble(), (float)(*pan)[1].asDouble());
                if (args.find("ortho_size"))
                    vp->orthoSize = std::clamp((float)args["ortho_size"].asDouble(vp->orthoSize), 16.f, 65536.f);
            }
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["view"] = view;
            out["camera"] = cameraJson(vp);
            return TextResult(out);
        }
        if (tool == "focus_entity") {
            PlacedEntity* ent = resolveEntityArg(args);
            glm::vec3 center(0.f);
            float radius = 64.f;
            if (ent) {
                const auto angles = entityAngles(*ent);
                const AABB bounds = entityBounds(*ent, angles);
                center = bounds.IsEmpty() ? ent->origin : bounds.Center();
                radius = bounds.IsEmpty() ? 64.f : std::max(64.f, glm::length(bounds.Size()) * 0.5f);
                if (!selection_.IsSelected(ent->id)) {
                    selection_.Clear();
                    selection_.Select(ent->id);
                    selectedEntityId_ = ent->id;
                }
            } else if (selection_.Count() > 0) {
                AABB bounds;
                for (const auto& e : entities_) if (selection_.IsSelected(e.id)) {
                    const AABB b = entityBounds(e, entityAngles(e));
                    if (!b.IsEmpty()) { bounds.AddPoint(b.min); bounds.AddPoint(b.max); }
                }
                for (const auto& b : brushes_) if (selection_.IsSelected(b.id)) {
                    const AABB bb = b.ComputeBounds();
                    if (!bb.IsEmpty()) { bounds.AddPoint(bb.min); bounds.AddPoint(bb.max); }
                }
                if (!bounds.IsEmpty()) {
                    center = bounds.Center();
                    radius = std::max(64.f, glm::length(bounds.Size()) * 0.5f);
                }
            } else return ErrorResult("entity not found and nothing is selected");
            const std::string view = args.find("view") && args.find("view")->isString()
                ? args.find("view")->asString() : "3d";
            std::string lower = view;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            const float yaw = args.find("yaw") ? (float)args["yaw"].asDouble(45.0) : 45.f;
            const float pitch = args.find("pitch") ? (float)args["pitch"].asDouble(30.0) : 30.f;
            const float distance = args.find("distance")
                ? std::clamp((float)args["distance"].asDouble(0.0), 16.f, 32768.f)
                : std::clamp(radius * 3.2f, 128.f, 8192.f);
            if (lower == "3d" || lower == "all") {
                const glm::vec3 dir(std::cos(glm::radians(pitch)) * std::cos(glm::radians(yaw)),
                                    std::cos(glm::radians(pitch)) * std::sin(glm::radians(yaw)),
                                    std::sin(glm::radians(pitch)));
                vp3D_->target = center;
                vp3D_->eye = center - dir * distance;
                vp3D_->yaw = yaw;
                vp3D_->pitch = pitch;
            }
            if (lower == "top" || lower == "all") {
                vpTop_->pan = glm::vec2(center.x, center.y);
                vpTop_->orthoSize = std::clamp(radius * 4.f, 64.f, 8192.f);
            }
            if (lower == "front" || lower == "all") {
                vpFront_->pan = glm::vec2(center.y, center.z);
                vpFront_->orthoSize = std::clamp(radius * 4.f, 64.f, 8192.f);
            }
            if (lower == "side" || lower == "all") {
                vpSide_->pan = glm::vec2(center.x, center.z);
                vpSide_->orthoSize = std::clamp(radius * 4.f, 64.f, 8192.f);
            }
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["center"] = Vec3Json(center);
            out["radius"] = radius;
            out["camera_3d"] = cameraJson(vp3D_.get());
            return TextResult(out);
        }
        if (tool == "frame_map") {
            FrameMap();
            return TextResult(cameraJson(vp3D_.get()));
        }
        if (tool == "screenshot") {
            std::string view = args.find("view") && args.find("view")->isString()
                ? args.find("view")->asString() : "3d";
            std::string lower = view;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            int width = args.find("width") ? (int)args["width"].asInt(1280) : 1280;
            int height = args.find("height") ? (int)args["height"].asInt(720) : 720;
            width = std::clamp(width, 64, 2048);
            height = std::clamp(height, 64, 2048);

            std::vector<Viewport*> views;
            if (lower == "all") {
                views = { vp3D_.get(), vpTop_.get(), vpFront_.get(), vpSide_.get() };
            } else {
                Viewport* vp = viewportForName(lower);
                if (!vp) return ErrorResult("viewport not initialized");
                views.push_back(vp);
            }

            // Save and optionally override the 3D camera only for this capture.
            const glm::vec3 savedEye = vp3D_->eye, savedTarget = vp3D_->target;
            const float savedFov = vp3D_->fov, savedYaw = vp3D_->yaw, savedPitch = vp3D_->pitch;
            bool restoreCamera = false;

            auto focusEntityForCapture = [&](const Json& eargs) {
                if (PlacedEntity* ent = resolveEntityArg(eargs)) {
                    const auto angles = entityAngles(*ent);
                    const AABB bounds = entityBounds(*ent, angles);
                    const glm::vec3 center = bounds.IsEmpty() ? ent->origin : bounds.Center();
                    const float radius = bounds.IsEmpty() ? 64.f : std::max(32.f, glm::length(bounds.Size()) * 0.5f);
                    const float distance = std::clamp(radius * 3.2f, 96.f, 8192.f);
                    const glm::vec3 dir(0.57735f, 0.57735f, 0.57735f);
                    vp3D_->target = center;
                    vp3D_->eye = center - glm::normalize(dir) * distance;
                    const glm::vec3 fwd = glm::normalize(vp3D_->target - vp3D_->eye);
                    vp3D_->yaw = glm::degrees(std::atan2(fwd.y, fwd.x));
                    vp3D_->pitch = glm::degrees(std::asin(std::clamp(fwd.z, -1.f, 1.f)));
                    restoreCamera = true;
                }
            };
            if (const Json* entityArg = args.find("entity"); entityArg && entityArg->isObject()) {
                focusEntityForCapture(*entityArg);
            } else if (const Json* entityArg = args.find("entity"); entityArg && (entityArg->isNumber() || entityArg->isString())) {
                Json tmp = Json::ObjectValue();
                tmp["id"] = *entityArg;
                focusEntityForCapture(tmp);
            }
            glm::vec3 eyeVec(0.f), targetVec(0.f);
            if (args.find("eye") && ParseVec3(args.find("eye"), eyeVec)) { vp3D_->eye = eyeVec; restoreCamera = true; }
            if (args.find("target") && ParseVec3(args.find("target"), targetVec)) { vp3D_->target = targetVec; restoreCamera = true; }
            if (args.find("fov")) { vp3D_->fov = std::clamp((float)args["fov"].asDouble(vp3D_->fov), 15.f, 120.f); restoreCamera = true; }
            if (args.find("eye") || args.find("target")) {
                const glm::vec3 fwd = vp3D_->target - vp3D_->eye;
                if (glm::length(fwd) > 1e-4f) {
                    const glm::vec3 n = glm::normalize(fwd);
                    vp3D_->yaw = glm::degrees(std::atan2(n.y, n.x));
                    vp3D_->pitch = glm::degrees(std::asin(std::clamp(n.z, -1.f, 1.f)));
                }
            }

            Json result = Json::ObjectValue();
            Json content = Json::ArrayValue();
            Json meta = Json::ObjectValue();
            meta["width"] = width;
            meta["height"] = height;
            meta["views"] = (long long)views.size();
            meta["camera_3d"] = cameraJson(vp3D_.get());
            Json textItem = Json::ObjectValue();
            textItem["type"] = "text";
            textItem["text"] = "Rendered " + std::to_string(views.size()) + " viewport image(s) at " +
                std::to_string(width) + "x" + std::to_string(height) + ".\n" + meta.dump(true);
            content.push_back(std::move(textItem));

            auto sceneDraw = [this](Viewport& vp) { RenderScene(vp); };
            for (Viewport* vp : views) {
                std::vector<unsigned char> rgba;
                if (!vp->RenderToPixels(width, height, sceneDraw, rgba)) {
                    if (restoreCamera) {
                        vp3D_->eye = savedEye; vp3D_->target = savedTarget; vp3D_->fov = savedFov;
                        vp3D_->yaw = savedYaw; vp3D_->pitch = savedPitch;
                    }
                    return ErrorResult("OpenGL failed to render viewport screenshot");
                }
                const std::string png = EncodePng(rgba, width, height);
                if (png.empty()) {
                    if (restoreCamera) {
                        vp3D_->eye = savedEye; vp3D_->target = savedTarget; vp3D_->fov = savedFov;
                        vp3D_->yaw = savedYaw; vp3D_->pitch = savedPitch;
                    }
                    return ErrorResult("PNG encoding failed");
                }
                Json image = Json::ObjectValue();
                image["type"] = "image";
                image["mimeType"] = "image/png";
                image["data"] = Base64Encode(reinterpret_cast<const unsigned char*>(png.data()), png.size());
                content.push_back(std::move(image));
            }
            if (restoreCamera) {
                vp3D_->eye = savedEye; vp3D_->target = savedTarget; vp3D_->fov = savedFov;
                vp3D_->yaw = savedYaw; vp3D_->pitch = savedPitch;
            }
            result["content"] = std::move(content);
            result["isError"] = false;
            return result.dump();
        }
        if (tool == "save_map") {
            std::filesystem::path path = currentMapPath_;
            if (const Json* p = args.find("path"); p && p->isString() && !p->asString().empty())
                path = p->asString();
            if (path.empty()) return ErrorResult("no map path set; provide 'path' or open a map first");
            if (path.extension().empty()) path += ".vmf";
            if (!SaveVMF(path)) return ErrorResult("failed to save VMF to " + path.string());
            if (args.find("path")) SetCurrentMapPath(path);
            mapStatus_ = "Saved " + currentMapPath_.filename().string();
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["saved"] = path.string();
            return TextResult(out);
        }
        if (tool == "open_map" || tool == "load_map") {
            const Json* pathArg = args.find("path");
            if (!pathArg || !pathArg->isString() || pathArg->asString().empty())
                return ErrorResult("path required");
            const std::filesystem::path path = pathArg->asString();
            if (!LoadVMF(path)) return ErrorResult("Unable to read VMF path: " + path.string());
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["map_path"] = currentMapPath_.string();
            out["entities"] = (long long)entities_.size();
            out["brushes"] = (long long)brushes_.size();
            return TextResult(out);
        }
        if (tool == "new_map") {
            bool starter = false;
            if (const Json* s = args.find("starter"); s && s->asBool(false)) starter = true;
            if (const Json* s = args.find("create_starter_room"); s && s->asBool(false)) starter = true;
            if (starter) {
                NewMap();
            } else {
                brushes_.clear();
                entities_.clear();
                entityIO_.Clear();
                selection_.Clear();
                entityKeyValues_.clear();
                selectedEntityId_ = 0;
                selectedBrushId_ = 0;
                nextBrushId_ = 1;
                undoStack_.Clear();
                CancelPlacement();
                gizmo_ = GizmoState{};
                SetCurrentMapPath({});
                mapStatus_ = "New map";
            }
            Json out = Json::ObjectValue();
            out["ok"] = true;
            out["entities"] = (long long)entities_.size();
            out["brushes"] = (long long)brushes_.size();
            return TextResult(out);
        }
        if (tool == "undo") {
            const bool done = undoStack_.Undo();
            Json out = Json::ObjectValue();
            out["ok"] = done;
            out["can_undo"] = undoStack_.CanUndo();
            out["can_redo"] = undoStack_.CanRedo();
            if (!done) out["message"] = "Nothing to undo";
            return TextResult(out);
        }
        if (tool == "redo") {
            const bool done = undoStack_.Redo();
            Json out = Json::ObjectValue();
            out["ok"] = done;
            out["can_undo"] = undoStack_.CanUndo();
            out["can_redo"] = undoStack_.CanRedo();
            if (!done) out["message"] = "Nothing to redo";
            return TextResult(out);
        }
        return ErrorResult("Unknown MCP tool: " + tool);
    } catch (const std::exception& e) {
        return ErrorResult(e.what());
    } catch (...) {
        return ErrorResult("Unknown editor error");
    }
}
