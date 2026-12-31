#include "EasyHammer/EntityIO.h"

void EntityIO::AddLink(const IOLink& link) {
    links_.push_back(link);
}

void EntityIO::RemoveLink(size_t index) {
    if (index < links_.size()) links_.erase(links_.begin() + index);
}

void EntityIO::RemapEntityId(uint32_t from, uint32_t to) {
    for (auto& link : links_) {
        if (link.srcEntityId == from) link.srcEntityId = to;
        if (link.dstEntityId == from) link.dstEntityId = to;
    }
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

std::string EncodeConnection(const IOLink& link, const std::string& targetName) {
    const char separator = (targetName.find(',') != std::string::npos ||
        link.dstInput.find(',') != std::string::npos ||
        link.parameter.find(',') != std::string::npos) ? '\x1b' : ',';
    return targetName + separator + link.dstInput + separator + link.parameter +
        separator + std::to_string(link.delay) + separator + std::to_string(link.timesToFire);
}

bool DecodeConnection(const std::string& value, IOLink& link) {
    const char separator = value.find('\x1b') != std::string::npos ? '\x1b' : ',';
    std::vector<std::string> fields;
    size_t start = 0;
    for (;;) {
        size_t end = value.find(separator, start);
        fields.push_back(value.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (fields.size() != 5 || fields[0].empty() || fields[1].empty()) return false;
    try {
        size_t delayEnd = 0, countEnd = 0;
        float delay = std::stof(fields[3], &delayEnd);
        int count = std::stoi(fields[4], &countEnd);
        if (delayEnd != fields[3].size() || countEnd != fields[4].size()) return false;
        link.externalTarget = fields[0];
        link.dstInput = fields[1];
        link.parameter = fields[2];
        link.delay = delay;
        link.timesToFire = count;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}
