#include "EasyHammer/VMF.h"

#include <kvpp/KV1Writer.h>
#include <kvpp/kvpp.h>
#include <sourcepp/FS.h>

#include <filesystem>
#include <fstream>
#include <sstream>

// ---------------------------------------------------------------------------
// Copy a kvpp::KV1ElementReadable subtree into an owned KVElement tree.
// string_views from kvpp point into its backing buffer, so we copy into std::string.
// ---------------------------------------------------------------------------
static void CopyKV1Element(const kvpp::KV1ElementReadable<>& src, KVElement& dst) {
    dst.key = std::string(src.getKey());
    dst.value = std::string(src.getValue());
    dst.conditional = std::string(src.getConditional());
    for (const auto& child : src.getChildren()) {
        KVElement c;
        CopyKV1Element(child, c);
        dst.children.push_back(std::move(c));
    }
}

// ---------------------------------------------------------------------------
// Append an owned KVElement subtree onto a kvpp::KV1ElementWritable.
// ---------------------------------------------------------------------------
static void AppendKV1Children(auto& parent,
                              const std::vector<KVElement>& children) {
    for (const auto& c : children) {
        auto& w = parent.addChild(c.key, c.value);
        if (!c.conditional.empty()) w.setConditional(c.conditional);
        AppendKV1Children(w, c.children);
    }
}

// ---------------------------------------------------------------------------
// KeyValues text parse (kvpp) / write (kvpp::KV1Writer)
// ---------------------------------------------------------------------------

KVDocument ParseKeyValues(const std::string& text) {
    KVDocument doc;
    try {
        kvpp::KV1 kv1(text);
        for (const auto& child : kv1.getChildren()) {
            KVElement e;
            CopyKV1Element(child, e);
            doc.root.push_back(std::move(e));
        }
    } catch (const std::exception& e) {
        (void)e;
    }
    return doc;
}

std::string WriteKeyValues(const KVDocument& doc, int /*indent*/) {
    kvpp::KV1Writer writer{"", false};
    for (const auto& elem : doc.root) {
        auto& w = writer.addChild(elem.key, elem.value);
        if (!elem.conditional.empty()) w.setConditional(elem.conditional);
        AppendKV1Children(w, elem.children);
    }
    return writer.bake();
}

bool LoadVMF(const std::filesystem::path& path, KVDocument& doc) {
    bool exists = false;
    std::string content = sourcepp::fs::readFileText(path, exists);
    if (!exists) return false;
    try {
        doc = ParseKeyValues(content);
    } catch (...) {
        return false;
    }
    return true;
}

bool SaveVMF(const std::filesystem::path& path, const KVDocument& doc) {
    std::string text = WriteKeyValues(doc);
    return sourcepp::fs::writeFileText(path, text);
}

// ---------------------------------------------------------------------------
// Convenience child lookup on the owned KVElement tree
// ---------------------------------------------------------------------------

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
