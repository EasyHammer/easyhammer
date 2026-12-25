#pragma once

#include <unordered_set>
#include <cstdint>

// Selection tracks which entities/brushes are currently selected.
class Selection {
public:
    using Id = uint32_t;

    void Select(Id id) { selected_.insert(id); }
    void Deselect(Id id) { selected_.erase(id); }
    void Clear() { selected_.clear(); }
    bool IsSelected(Id id) const { return selected_.find(id) != selected_.end(); }
    const std::unordered_set<Id>& GetSelected() const { return selected_; }
    size_t Count() const { return selected_.size(); }

    // Toggle selection of an id
    void Toggle(Id id) {
        if (IsSelected(id)) Deselect(id);
        else Select(id);
    }

private:
    std::unordered_set<Id> selected_;
};
