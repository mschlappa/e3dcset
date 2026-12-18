#include "TagFile.h"
#include "Input.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace {
struct Category { const char* name; const char* title; };
const Category categories[] = {
    {"", ""}, {"EMS", "Energy Management"}, {"BAT", "Battery"},
    {"PVI", "PV Inverter"}, {"PM", "Power Meter"}, {"WB", "Wallbox"},
    {"DCDC", "DC/DC Converter"}, {"INFO", "System Info"}, {"DB", "Database"},
    {"SYS", "System"}, {"EP", "Notstrom"}
};
static_assert(sizeof(categories)/sizeof(*categories) == CATEGORY_MAX, "Tag categories");

std::string trim(const std::string& s) {
    auto first = s.find_first_not_of(" \t\r");
    return first == std::string::npos ? "" : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

std::string upper(std::string s) {
    for (char& c : s) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return s;
}

bool parseId(const std::string& text, uint32_t& id) {
    if (text.size() != 10 || text[0] != '0' || (text[1] != 'x' && text[1] != 'X') ||
        text.find_first_not_of("0123456789abcdefABCDEF", 2) != std::string::npos) return false;
    id = static_cast<uint32_t>(std::strtoul(text.c_str(), nullptr, 16));
    return id != 0;
}

bool parseLabel(const std::string& key, uint32_t& id, int64_t& value) {
    if (key.size() < 12 || key[10] != ':' || !parseId(key.substr(0, 10), id)) return false;
    const char* start = key.c_str() + 11;
    char* end;
    errno = 0;
    value = std::strtoll(start, &end, 10);
    return !errno && end != start && !*end;
}
}

bool TagFile::load(const char* path, bool check) {
    std::ifstream file(path);
    if (!file) {
        fprintf(stderr, "Tag-Datei '%s' nicht lesbar. Pfad mit -t prüfen.\n", path);
        return false;
    }
    int section = 0;
    size_t number = 0, errors = 0;
    auto error = [&](const char* reason) {
        fprintf(stderr, "%s:%zu: %s\n", path, number, reason);
        ++errors;
    };
    std::string line;
    while (std::getline(file, line)) {
        ++number;
        if (line.find('\0') != std::string::npos) { error("Nullbyte in der Zeile"); continue; }
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto hash = line.find('#');
        std::string def = trim(line.substr(0, hash));
        if (def[0] == '[') {
            section = 0;
            if (def == "[INTERPRETATIONS]") section = -1;
            for (int i = 1; i < CATEGORY_MAX; ++i)
                if (def == std::string("[") + categories[i].name + "]") section = i;
            if (!section) error("Unbekannter Abschnitt");
            continue;
        }
        // Earlier distributions appended EP records after [INTERPRETATIONS].
        // They never defined usable tags. Preserve unrelated calls on upgrade.
        if (section == -1 && def.compare(0, 3, "EP_") == 0 &&
            def.find(":0x") != std::string::npos && def.find('=') == std::string::npos) {
            if (check) error("Alter EP-Eintrag. Unter [EP] als NAME = 0x12345678 # Text definieren.");
            continue;
        }
        if (!section) { error("Eintrag ohne gültigen Abschnitt"); continue; }
        auto eq = def.find('=');
        if (eq == std::string::npos) { error("Gleichheitszeichen fehlt"); continue; }
        std::string key = trim(def.substr(0, eq));
        std::string value = trim(def.substr(eq + 1));
        uint32_t id;
        if (section == -1) {
            int64_t numberValue;
            if (value.empty() || !parseLabel(key, id, numberValue))
                error("Wertetext als 0x12345678:Zahl = Text angeben");
            else if (!labels.emplace(std::make_pair(id, numberValue), value).second)
                error("Doppelter Wertetext");
            continue;
        }
        const std::string normalized = upper(key);
        if (key.empty() || (key[0] >= '0' && key[0] <= '9') ||
            normalized.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != std::string::npos) {
            error("Ungültiger Tag-Name");
            continue;
        }
        if (!parseId(value, id)) {
            error("Ungültige Kennung. Erwartet wird 0x mit acht Hex-Ziffern, Wert ungleich null.");
            continue;
        }
        if (!names.emplace(normalized, id).second) { error("Doppelter Tag-Name"); continue; }
        groups[section].push_back({key, id, hash == std::string::npos ? "" : trim(line.substr(hash + 1))});
    }
    if (file.bad()) error("Lesefehler");
    if (check && names.empty()) error("Keine Tag-Definitionen");
    if (check && !errors)
        printf("OK: %zu Tags, %zu Kategorien, %zu Wertetexte. Nur Dateiprüfung.\n",
               names.size(), groups.size(), labels.size());
    return errors == 0;
}

uint32_t TagFile::resolve(const char* name) const {
    auto it = names.find(upper(name));
    if (it == names.end()) invalid("Tag-Name nicht gefunden. Mit -l die Kategorien anzeigen.");
    return it->second;
}

const char* TagFile::description(uint32_t id) const {
    for (uint32_t candidate : {id & ~ResponseBit, id})
        for (const auto& group : groups)
            for (const auto& tag : group.second)
                if (tag.id == candidate) return tag.description.c_str();
    return nullptr;
}

const char* TagFile::interpret(uint32_t id, int64_t value) const {
    for (uint32_t candidate : {id, id & ~ResponseBit}) {
        auto it = labels.find({candidate, value});
        if (it != labels.end()) return it->second.c_str();
    }
    return nullptr;
}

void TagFile::list(int category) const {
    if (!category) {
        printf("\n=== Verfügbare RSCP Tag Kategorien ===\n\n");
        for (int i = 1; i < CATEGORY_MAX; ++i) {
            auto pos = groups.find(i);
            printf("  %d - %s (%s) (%zu Tags geladen)\n", i, categories[i].name, categories[i].title,
                   pos == groups.end() ? size_t(0) : pos->second.size());
        }
        printf("\n  -l NUMMER zeigt die Einträge. --check-tags prüft die Datei offline.\n");
        return;
    }
    auto pos = groups.find(category);
    if (pos == groups.end()) invalid("Keine Tags für diese Kategorie");
    printf("\n=== Kategorie %d: %s ===\n\n", category, categories[category].title);
    printf("%-30s %-12s %s\n", "Tag-Name", "Hex-Wert", "Beschreibung");
    for (const auto& entry : pos->second)
        printf("%-30s 0x%08X   %s\n", entry.name.c_str(), entry.id, entry.description.c_str());
}
