#include "EasyHammer/FGDParse.h"

#include <fstream>
#include <sstream>
#include <cstring>

namespace {

struct FGDParser {
    const char* p;
    const char* end;

    FGDParser(const char* start, const char* end) : p(start), end(end) {}

    void SkipWhitespace() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    }

    // Skip a C++-style comment (// ...)
    void SkipComment() {
        if (p + 1 < end && p[0] == '/' && p[1] == '/') {
            while (p < end && *p != '\n') ++p;
        }
    }

    // Skip /* ... */ block comments
    void SkipBlockComment() {
        if (p + 1 < end && p[0] == '/' && p[1] == '*') {
            p += 2;
            while (p + 1 < end && !(p[0] == '*' && p[1] == '/')) ++p;
            if (p + 1 < end) p += 2;
        }
    }

    void SkipAllComments() {
        while (true) {
            SkipWhitespace();
            if (p + 1 < end && p[0] == '/' && p[1] == '/') { SkipComment(); continue; }
            if (p + 1 < end && p[0] == '/' && p[1] == '*') { SkipBlockComment(); continue; }
            break;
        }
    }

    // Read an identifier token
    std::string ReadToken() {
        SkipAllComments();
        std::string out;
        while (p < end && (std::isalnum((unsigned char)*p) || *p == '_' || *p == '.' || *p == '/' || *p == '-')) {
            out += *p;
            ++p;
        }
        return out;
    }

    // Read a quoted string
    std::string ReadQuotedString() {
        SkipAllComments();
        std::string out;
        if (p < end && *p == '"') {
            ++p;  // skip opening quote
            while (p < end && *p != '"') {
                if (*p == '\\' && p + 1 < end) {
                    ++p;
                    switch (*p) {
                        case 'n': out += '\n'; break;
                        case 't': out += '\t'; break;
                        case 'r': out += '\r'; break;
                        case '"': out += '"'; break;
                        case '\\': out += '\\'; break;
                        default: out += *p; break;
                    }
                    ++p;
                } else {
                    out += *p;
                    ++p;
                }
            }
            if (p < end && *p == '"') ++p;  // skip closing quote
        }
        return out;
    }

    // Expect a specific character
    bool Expect(char c) {
        SkipAllComments();
        if (p < end && *p == c) { ++p; return true; }
        return false;
    }

    // Parse a class property: key(value)
    bool ParseClassProperty(std::string& key, std::string& value) {
        key = ReadToken();
        if (key.empty()) return false;
        SkipAllComments();
        if (!Expect('(')) return false;
        value = ReadToken();
        Expect(')');
        return true;
    }
};

} // namespace

FGDDocument ParseFGD(const std::filesystem::path& path) {
    FGDDocument doc;

    std::ifstream file(path, std::ios::binary);
    if (!file) return doc;

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    FGDParser parser(content.c_str(), content.c_str() + content.size());

    while (parser.p < parser.end) {
        parser.SkipAllComments();
        if (parser.p >= parser.end) break;

        // Look for @PointClass, @SolidClass, @BaseClass
        if (*parser.p == '@') {
            ++parser.p;  // skip @
            std::string classKeyword = parser.ReadToken();  // PointClass, SolidClass, etc.
            (void)classKeyword;

            FGDEntity ent;

            // Parse class properties: base(), size(), model(), icon(), etc.
            while (true) {
                parser.SkipAllComments();
                if (parser.p >= parser.end || *parser.p == '[' || *parser.p == '@') break;
                std::string key, value;
                if (!parser.ParseClassProperty(key, value)) break;
                ent.classProperties.emplace_back(std::move(key), std::move(value));
            }

            // Expect '[' to start fields
            if (!parser.Expect('[')) continue;

            // Parse fields, flags, inputs, outputs until ']'
            while (parser.p < parser.end) {
                parser.SkipAllComments();
                if (parser.p >= parser.end || *parser.p == ']') break;

                // Read field type
                std::string type = parser.ReadToken();
                if (type.empty()) break;

                // Skip comments
                parser.SkipAllComments();

                // Check for "flags" keyword
                if (type == "flags") {
                    // Flag group
                    parser.SkipAllComments();
                    std::string flagGroupName = parser.ReadToken();
                    parser.SkipAllComments();
                    if (!parser.Expect('[')) continue;

                    FGDFlagGroup fg;
                    fg.name = flagGroupName;

                    while (parser.p < parser.end) {
                        parser.SkipAllComments();
                        if (parser.p >= parser.end || *parser.p == ']') break;

                        std::string flagName = parser.ReadToken();
                        if (flagName.empty()) break;

                        parser.SkipAllComments();
                        if (!parser.Expect('(')) continue;
                        std::string flagValueStr = parser.ReadToken();
                        parser.Expect(')');

                        uint64_t flagValue = 0;
                        if (!flagValueStr.empty()) {
                            try { flagValue = std::stoull(flagValueStr); } catch (...) {}
                        }

                        FGDFflag fl;
                        fl.value = flagValue;
                        fl.displayName = flagName;

                        parser.SkipAllComments();
                        if (parser.Expect(':')) {
                            fl.displayName = parser.ReadQuotedString();
                        }
                        parser.SkipAllComments();
                        if (parser.Expect(':')) {
                            std::string def = parser.ReadQuotedString();
                            fl.enabledByDefault = (def == "1" || def == "true");
                        }

                        fg.flags.push_back(std::move(fl));
                    }
                    parser.Expect(']');
                    ent.flagGroups.push_back(std::move(fg));
                    continue;
                }

                // Regular field: name(type) : "display" : "default" : "desc"
                FGDField field;
                field.name = type;

                parser.SkipAllComments();
                if (!parser.Expect('(')) continue;
                field.valueType = parser.ReadToken();
                parser.Expect(')');

                parser.SkipAllComments();
                if (parser.Expect(':')) {
                    field.displayName = parser.ReadQuotedString();
                }
                parser.SkipAllComments();
                if (parser.Expect(':')) {
                    field.defaultValue = parser.ReadQuotedString();
                }
                parser.SkipAllComments();
                if (parser.Expect(':')) {
                    field.description = parser.ReadQuotedString();
                }

                ent.fields.push_back(std::move(field));
            }

            parser.Expect(']');
            doc.entities.push_back(std::move(ent));
        } else {
            ++parser.p;
        }
    }

    return doc;
}

const FGDEntity* FindEntity(const FGDDocument& doc, const std::string& classType) {
    for (const auto& ent : doc.entities) {
        if (ent.classType == classType) return &ent;
    }
    return nullptr;
}

// Beginner curated palette: commonly used Portal 2 entities
const std::vector<std::string> kBeginnerPalette = {
    "prop_cube",
    "func_button",
    "trigger_catapult",  // Faith Plate
    "prop_floor_button",
    "light_bridge",
    "prop_survival_funnel",  // Funnel
    "env_laser",             // Laser
    "prop_door_rotating",    // Exit Door
    "func_wall",             // Wall
};
