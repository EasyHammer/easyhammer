#include "EasyHammer/VMF.h"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cctype>

// ---------------------------------------------------------------------------
// KeyValues v1 text parser
// ---------------------------------------------------------------------------

namespace {

struct KVParser {
    const char* p;
    const char* end;

    KVParser(const char* start, const char* end) : p(start), end(end) {}

    void SkipWhitespace() {
        while (p < end && std::isspace((unsigned char)*p)) ++p;
    }

    // Read a quoted C-style string (with escape sequences)
    std::string ReadQuotedString() {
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
                        case '\"': out += '"'; break;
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
        } else {
            // Unquoted token (read until whitespace or brace)
            while (p < end && !std::isspace((unsigned char)*p) && *p != '{' && *p != '}' && *p != '"') {
                out += *p;
                ++p;
            }
        }
        return out;
    }

    // Read a conditional [key] if present
    std::string ReadConditional() {
        SkipWhitespace();
        if (p < end && *p == '[') {
            ++p;
            std::string cond = ReadQuotedString();
            SkipWhitespace();
            if (p < end && *p == ']') ++p;
            return cond;
        }
        return "";
    }

    // Parse a sequence of elements until '}' or end
    void ParseElements(std::vector<KVElement>& out) {
        while (p < end) {
            SkipWhitespace();
            if (p >= end) break;
            if (*p == '}') { ++p; return; }  // end of current block

            // Read key
            std::string key = ReadQuotedString();
            if (key.empty()) break;

            // Read conditional
            std::string cond = ReadConditional();

            SkipWhitespace();

            KVElement elem;
            elem.key = key;
            elem.conditional = cond;

            if (p < end && *p == '{') {
                // Block value - recurse
                ++p;  // skip '{'
                elem.value = "";
                ParseElements(elem.children);
            } else {
                // String value
                elem.value = ReadQuotedString();
            }
            out.push_back(std::move(elem));
        }
    }
};

} // namespace

KVDocument ParseKeyValues(const std::string& text) {
    KVDocument doc;
    KVParser parser(text.c_str(), text.c_str() + text.size());
    parser.ParseElements(doc.root);
    return doc;
}

std::string WriteKeyValues(const KVDocument& doc, int indent) {
    std::ostringstream os;
    for (const auto& elem : doc.root) {
        for (int i = 0; i < indent; ++i) os << "  ";
        os << "\"" << elem.key << "\"";
        if (!elem.conditional.empty()) os << "[" << elem.conditional << "]";
        if (elem.children.empty()) {
            os << " \"" << elem.value << "\"\n";
        } else {
            os << "\n";
            for (int i = 0; i < indent; ++i) os << "  ";
            os << "{\n";
            KVDocument childDoc;
            childDoc.root = elem.children;
            os << WriteKeyValues(childDoc, indent + 1);
            for (int i = 0; i < indent; ++i) os << "  ";
            os << "}\n";
        }
    }
    return os.str();
}

bool LoadVMF(const std::filesystem::path& path, KVDocument& doc) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    try {
        doc = ParseKeyValues(content);
    } catch (...) {
        return false;
    }
    return true;
}

bool SaveVMF(const std::filesystem::path& path, const KVDocument& doc) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << WriteKeyValues(doc);
    return file.good();
}

const KVElement* FindChild(const KVElement& parent, const std::string& key) {
    for (const auto& child : parent.children) {
        if (child.key == key) return &child;
    }
    return nullptr;
}

KVElement* FindChild(KVElement& parent, const std::string& key) {
    for (auto& child : parent.children) {
        if (child.key == key) return &child;
    }
    return nullptr;
}

std::vector<KVElement*> FindChildren(KVElement& parent, const std::string& key) {
    std::vector<KVElement*> result;
    for (auto& child : parent.children) {
        if (child.key == key) result.push_back(&child);
    }
    return result;
}

std::vector<const KVElement*> FindChildren(const KVElement& parent, const std::string& key) {
    std::vector<const KVElement*> result;
    for (const auto& child : parent.children) {
        if (child.key == key) result.push_back(&child);
    }
    return result;
}

KVElement& GetOrCreateChild(KVElement& parent, const std::string& key) {
    if (auto* existing = FindChild(parent, key)) return *existing;
    parent.children.emplace_back(key, "");
    return parent.children.back();
}

KVElement& AddChild(KVElement& parent, std::string key, std::string value) {
    parent.children.emplace_back(std::move(key), std::move(value));
    return parent.children.back();
}
