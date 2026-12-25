#pragma once

#include <string>
#include <vector>
#include <map>
#include <variant>
#include <filesystem>

// A single FGD keyvalue field definition.
struct FGDField {
    std::string name;
    std::string valueType;   // e.g. "string", "float", "integer", "boolean", "target_destination"
    std::string displayName;
    std::string defaultValue;
    std::string description;
    bool readonly = false;
    bool reportable = false;
};

// A flag definition.
struct FGDFflag {
    uint64_t value;
    std::string displayName;
    bool enabledByDefault = false;
    std::string description;
};

// A flag group (e.g. "Spawnflags").
struct FGDFlagGroup {
    std::string name;
    std::string displayName;
    std::vector<FGDFflag> flags;
};

// An input/output definition.
struct FGDIO {
    std::string name;
    std::string valueType;
    std::string description;
};

// An entity class definition from an FGD file.
struct FGDEntity {
    std::string classType;      // e.g. "prop_cube"
    std::string description;
    std::vector<std::pair<std::string,std::string>> classProperties;  // base(), size(), model(), icon()
    std::vector<FGDField> fields;
    std::vector<FGDFlagGroup> flagGroups;
    std::vector<FGDIO> inputs;
    std::vector<FGDIO> outputs;
};

// Parsed FGD document.
struct FGDDocument {
    std::vector<FGDEntity> entities;
};

// Parse an FGD file. Returns empty document on error (does not throw).
FGDDocument ParseFGD(const std::filesystem::path& path);

// Find an entity by class type
const FGDEntity* FindEntity(const FGDDocument& doc, const std::string& classType);

// Beginner curated palette: class names for easy entity placement
extern const std::vector<std::string> kBeginnerPalette;
