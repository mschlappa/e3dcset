#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

constexpr uint32_t ResponseBit = 0x00800000u;

class TagFile {
    struct Entry {
        std::string name;
        uint32_t id;
        std::string description;
    };
    std::map<int, std::vector<Entry>> groups;
    std::map<std::string, uint32_t> names;
    std::map<std::pair<uint32_t, int64_t>, std::string> labels;
public:
    bool load(const char* path, bool check);
    void list(int category) const;
    uint32_t resolve(const char* name) const;
    const char* description(uint32_t id) const;
    const char* interpret(uint32_t id, int64_t value) const;
};
