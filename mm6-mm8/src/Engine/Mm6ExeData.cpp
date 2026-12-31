#include "Mm6ExeData.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Resources/EngineFileSystem.h"

#include "Library/Logger/Logger.h"

Mm6ExeData mm6ExeData;
Mm6ExeData mm8ExeData;

template<class T>
static T readAt(const Blob &blob, size_t offset) {
    T result{};
    if (offset + sizeof(T) <= blob.size())
        memcpy(&result, static_cast<const char *>(blob.data()) + offset, sizeof(T));
    return result;
}

bool Mm6ExeData::load(bool mm8) {
    _loaded = false;
    const char *fileName = mm8 ? "mm8-rel.exe" : "mm6.exe";
    if (!dfs->exists(fileName)) {
        MM_WARNING("{} not found, tables stored in the executable are not available", fileName);
        return false;
    }
    const Blob exe = dfs->read(fileName);

    uint32_t pe = readAt<uint32_t>(exe, 0x3C);
    uint16_t sectionCount = readAt<uint16_t>(exe, pe + 6);
    uint16_t optionalHeaderSize = readAt<uint16_t>(exe, pe + 20);
    _imageBase = readAt<uint32_t>(exe, pe + 24 + 28);

    _sections.clear();
    size_t sectionHeader = pe + 24 + optionalHeaderSize;
    for (int i = 0; i < sectionCount; i++, sectionHeader += 40) {
        Section section;
        section.virtualAddress = readAt<uint32_t>(exe, sectionHeader + 12);
        section.rawSize = readAt<uint32_t>(exe, sectionHeader + 16);
        section.rawOffset = readAt<uint32_t>(exe, sectionHeader + 20);
        const bool isCode = readAt<uint32_t>(exe, sectionHeader + 36) & 0x20000000, isResource = readAt<uint32_t>(exe, sectionHeader) == 0x7273722E;
        if (isCode || isResource || section.rawOffset >= exe.size())
            continue;
        const uint8_t *begin = static_cast<const uint8_t *>(exe.data()) + section.rawOffset;
        section.data.assign(begin, begin + std::min<size_t>(section.rawSize, exe.size() - section.rawOffset));
        _sections.push_back(std::move(section));
    }

    _loaded = true;

    // House movie #1 is the Castle Ironfist blacksmith in every MM6 1.1 build. MM8 starting strength of a troll is
    // 14, maximum 35.
    bool supported = mm8 ? bytes(0x4FFAD4, 2) == std::vector<uint8_t>{14, 35} : string(u32(0x4BE888 + 16)) == "blcksrch";
    if (!supported) {
        MM_WARNING("Unsupported MM6.exe version, tables stored in the executable are not available");
        _loaded = false;
    }
    return _loaded;
}

const Mm6ExeData::Section *Mm6ExeData::find(uint32_t address, size_t *offset) const {
    uint32_t rva = address - _imageBase;
    for (const Section &section : _sections) {
        if (rva >= section.virtualAddress && rva - section.virtualAddress < section.data.size()) {
            *offset = rva - section.virtualAddress;
            return &section;
        }
    }
    MM_ERROR("No table at {:x} in the executable", address);
    return nullptr;
}

std::vector<uint8_t> Mm6ExeData::bytes(uint32_t address, size_t size) const {
    size_t offset;
    const Section *section = find(address, &offset);
    if (!section || offset + size > section->data.size())
        return {};
    return std::vector<uint8_t>(section->data.begin() + offset, section->data.begin() + offset + size);
}

uint32_t Mm6ExeData::u32(uint32_t address) const {
    std::vector<uint8_t> data = bytes(address, 4);
    uint32_t result = 0;
    if (data.size() == 4)
        memcpy(&result, data.data(), 4);
    return result;
}

std::string Mm6ExeData::string(uint32_t address) const {
    size_t offset;
    const Section *section = find(address, &offset);
    if (!section)
        return {};
    const char *begin = reinterpret_cast<const char *>(section->data.data()) + offset;
    return std::string(begin, strnlen(begin, section->data.size() - offset));
}
