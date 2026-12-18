#pragma once

#include <cstdint>
#include <ctime>

// Default values for history queries (required by E3DC device)
// Interval lengths in seconds. Period boundaries use the local calendar.
#define HISTORY_INTERVAL_DAY      900     // 15 minutes
#define HISTORY_INTERVAL_WEEK     3600    // 1 hour
#define HISTORY_INTERVAL_MONTH    86400   // 1 day
#define HISTORY_INTERVAL_YEAR     604800  // 1 week

struct Config {

    uint32_t MIN_LEISTUNG;
    uint32_t MAX_LEISTUNG;
    uint32_t MIN_LADUNGSMENGE;
    uint32_t MAX_LADUNGSMENGE;
    char server_ip[20];
    uint32_t server_port;
    char e3dc_user[128];
    char e3dc_password[128];
    char aes_password[128];

};

// Command Context - kapselt alle Kommandozeilen-bezogenen Zustände
struct CommandContext {
    // Control modes
    bool leistungAendern;
    bool automatischLeistungEinstellen;
    bool ladeLeistungGesetzt;
    bool entladeLeistungGesetzt;
    bool manuelleSpeicherladung;
    bool werteAbfragen;
    bool quietMode;
    bool listTags;
    bool checkTags = false;
    bool explicitTags = false;
    bool channelSpecified = false;
    uint16_t channel = 0;
    int listCategory;
    bool historieAbfrage;
    bool modulInfoDump;      // True wenn alle Modul-Werte abgefragt werden (-m)
    bool setEPReserve;       // True wenn Notstromreserve gesetzt werden soll (-E)
    bool indexSpecified = false;
    bool jsonOutput = false;
    bool systemInfo = false;
    bool watch = false;
    uint32_t watchInterval = 5;
    bool unixTimestamp = true;
    bool rawOutput;          // True wenn Einzelwerte statt Zusammenfassung (--raw)

    // Multi-DCB support
    bool needMoreDCBRequests;  // True wenn weitere DCB-Requests nötig sind
    uint8_t currentDCBIndex;   // Aktueller DCB-Index für Multi-Request
    uint8_t totalDCBs;         // Gesamtanzahl DCBs (aus DCB_COUNT)
    bool isFirstModuleDumpRequest;  // True für ersten Request (Battery-Level-Daten)

    // Power and energy settings
    uint32_t ladungsMenge;
    uint32_t ladeLeistung;
    uint32_t entladeLeistung;
    uint32_t leseTag;
    uint16_t batIndex;  // Batterie-Modul Index (0 = erstes Modul)
    float epReserveWh;  // Notstromreserve in Wh (-E)

    // History query parameters
    const char *historieDatum;        // Format: "YYYY-MM-DD" or "today"
    const char *historieTyp;          // "day", "week", "month", "year"
    uint32_t historieInterval;  // Actual interval sent to device
    uint32_t historieSpan;      // Actual span sent to device
    uint64_t rawCounter = 0;
    bool headerPrinted = false;
    time_t historieStartTime;   // Start timestamp for display

    // Configuration paths
    const char *configPath;
    const char *tagfilePath;
    const char *tagName;  // Speichert Tag-Namen für spätere Konvertierung

    // Constructor with defaults
    CommandContext() :
        leistungAendern(false),
        automatischLeistungEinstellen(false),
        ladeLeistungGesetzt(false),
        entladeLeistungGesetzt(false),
        manuelleSpeicherladung(false),
        werteAbfragen(false),
        quietMode(false),
        listTags(false),
        listCategory(0),
        historieAbfrage(false),
        modulInfoDump(false),
        setEPReserve(false),
        rawOutput(false),
        needMoreDCBRequests(false),
        currentDCBIndex(0),
        totalDCBs(0),
        isFirstModuleDumpRequest(true),
        ladungsMenge(0),
        ladeLeistung(0),
        entladeLeistung(0),
        leseTag(0),
        batIndex(0),
        epReserveWh(0.0f),
        historieDatum(NULL),
        historieTyp(NULL),
        historieInterval(HISTORY_INTERVAL_DAY),
        historieSpan(0),
        historieStartTime(0),
        configPath("e3dcset.config"),
        tagfilePath("e3dcset.tags"),
        tagName(NULL)
    {}
};

// Tag-Kategorien als Enum statt Magic Numbers
enum TagCategory {
    CATEGORY_OVERVIEW = 0,
    CATEGORY_EMS = 1,
    CATEGORY_BAT = 2,
    CATEGORY_PVI = 3,
    CATEGORY_PM = 4,
    CATEGORY_WB = 5,
    CATEGORY_DCDC = 6,
    CATEGORY_INFO = 7,
    CATEGORY_DB = 8,
    CATEGORY_SYS = 9,
    CATEGORY_EP = 10,
    CATEGORY_MAX = 11  // Für Validierung
};

[[noreturn]] void invalid(const char* reason);
void parseArguments(int argc, char** argv, CommandContext& ctx);
void readConfig(const CommandContext& ctx, Config& cfg, bool& debug);
void checkArguments(CommandContext& ctx, const Config& cfg);
