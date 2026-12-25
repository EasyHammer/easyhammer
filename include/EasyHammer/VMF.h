#pragma once

#include <string>
#include <vector>
#include <map>
#include <variant>
#include <filesystem>

// A KeyValues element: key + value + children.
// Used for lossless VMF (.vmf) read/write (KeyValues v1 text format).
struct KVElement {
    std::string key;
    std::string value;
    std::string conditional;  // [condition] for KeyValues
    std::vector<KVElement> children;

    KVElement() = default;
    KVElement(std::string k, std::string v) : key(std::move(k)), value(std::move(v)) {}
};

// A KeyValues document (root is an unnamed container).
struct KVDocument {
    std::vector<KVElement> root;
};

// ---------- KeyValues text parser / writer ----------

// Parse KeyValues v1 text from a string. Returns the document.
// Throws std::runtime_error on syntax error.
KVDocument ParseKeyValues(const std::string& text);

// Serialize a KeyValues document to text.
std::string WriteKeyValues(const KVDocument& doc, int indent = 0);

// ---------- VMF helpers ----------

// VMF file operations
bool LoadVMF(const std::filesystem::path& path, KVDocument& doc);
bool SaveVMF(const std::filesystem::path& path, const KVDocument& doc);

// Convenience: find a child element by key (first match)
const KVElement* FindChild(const KVElement& parent, const std::string& key);
KVElement* FindChild(KVElement& parent, const std::string& key);

// Convenience: get all children with a given key
std::vector<KVElement*> FindChildren(KVElement& parent, const std::string& key);
std::vector<const KVElement*> FindChildren(const KVElement& parent, const std::string& key);

// Convenience: get or create a child with the given key
KVElement& GetOrCreateChild(KVElement& parent, const std::string& key);

// Add a child element (key + value) and return a reference to it
KVElement& AddChild(KVElement& parent, std::string key, std::string value = {});
