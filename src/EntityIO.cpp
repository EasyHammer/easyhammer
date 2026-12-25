#include "EasyHammer/EntityIO.h"

void EntityIO::AddLink(const IOLink& link) {
    links_.push_back(link);
}

void EntityIO::RemoveLink(size_t index) {
    if (index < links_.size()) links_.erase(links_.begin() + index);
}

std::vector<size_t> EntityIO::FindLinksFrom(uint32_t entityId) const {
    std::vector<size_t> result;
    for (size_t i = 0; i < links_.size(); ++i) {
        if (links_[i].srcEntityId == entityId) result.push_back(i);
    }
    return result;
}

std::vector<size_t> EntityIO::FindLinksTo(uint32_t entityId) const {
    std::vector<size_t> result;
    for (size_t i = 0; i < links_.size(); ++i) {
        if (links_[i].dstEntityId == entityId) result.push_back(i);
    }
    return result;
}
