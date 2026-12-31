#pragma once

#include <string>
#include <vector>
#include <functional>
#include <cstdint>

// An entity output: fires an event that triggers another entity's input.
struct EntityOutput {
    std::string name;          // e.g. "OnTrigger", "OnStartTouch"
    std::string target;        // target entity name/targetname
    std::string targetInput;   // input to call on target
    float delay = 0.f;         // delay in seconds
    int timesToFire = -1;      // -1 = infinite
};

// An entity input: can be triggered by another entity's output.
struct EntityInput {
    std::string name;          // e.g. "Activate", "Enable", "Kill"
    std::string parameter;     // parameter value passed with the input
};

// An I/O link from one entity's output to another's input.
struct IOLink {
    uint32_t srcEntityId = 0;
    std::string srcOutput;
    uint32_t dstEntityId = 0;
    std::string dstInput;
    float delay = 0.f;
    bool enabled = true;
    std::string parameter;
    int timesToFire = -1;
    std::string externalTarget;
};

// Source VMF stores the output name as the key and five fields as its value.
std::string EncodeConnection(const IOLink& link, const std::string& targetName);
bool DecodeConnection(const std::string& value, IOLink& link);

// Entity I/O editor state: manages IO links between entities.
class EntityIO {
public:
    // Add a link
    void AddLink(const IOLink& link);

    // Remove a link by index
    void RemoveLink(size_t index);

    // Get all links
    const std::vector<IOLink>& links() const { return links_; }

    // Replace references to an entity id after an id remap.
    void RemapEntityId(uint32_t from, uint32_t to);

    // Find links from a source entity
    std::vector<size_t> FindLinksFrom(uint32_t entityId) const;

    // Find links to a destination entity
    std::vector<size_t> FindLinksTo(uint32_t entityId) const;

    // Clear all links
    void Clear() { links_.clear(); }

private:
    std::vector<IOLink> links_;
};
