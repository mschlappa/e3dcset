#include "Input.h"
#include <arpa/inet.h>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <getopt.h>
#include <map>
#include <set>
#include <string>
#include <strings.h>

[[noreturn]] void invalid(const char* reason) {
    fprintf(stderr, "Fehler: %s\n", reason);
    exit(EXIT_FAILURE);
}

// Validate the supplied date before mktime can normalize it to a different day.
static void prepareHistory(CommandContext& ctx) {
    const char* date = ctx.historieDatum;
    time_t now = time(nullptr);
    tm start = {};
    if (!strcmp(date, "today")) {
        if (!localtime_r(&now, &start)) invalid("Lokale Zeit unbekannt");
    } else {
        int y, m, d;
        if (strlen(date) != 10 || date[4] != '-' || date[7] != '-' ||
            strspn(date, "0123456789-") != 10 ||
            sscanf(date, "%4d-%2d-%2d", &y, &m, &d) != 3 ||
            y < 1970 || m < 1 || m > 12 || d < 1 || d > 31)
            invalid("Datum als YYYY-MM-DD oder today angeben");
        start.tm_year = y - 1900;
        start.tm_mon = m - 1;
        start.tm_mday = d;
        start.tm_hour = 12;
        start.tm_isdst = -1;
        if (mktime(&start) == time_t(-1) || start.tm_mday != d || start.tm_mon != m - 1)
            invalid("Ungültiges Kalenderdatum");
    }
    const std::string type = ctx.historieTyp;
    if (type == "week") start.tm_mday -= (start.tm_wday + 6) % 7;
    if (type == "month" || type == "year") start.tm_mday = 1;
    if (type == "year") start.tm_mon = 0;
    start.tm_sec = start.tm_min = start.tm_hour = 0;
    start.tm_isdst = -1;
    time_t begin = mktime(&start);
    tm end = start;
    if (type == "year") ++end.tm_year;
    else if (type == "month") ++end.tm_mon;
    else end.tm_mday += type == "week" ? 7 : 1;
    end.tm_isdst = -1;
    time_t finish = mktime(&end);
    if (begin < 0 || finish <= begin || difftime(finish, begin) > UINT32_MAX)
        invalid("Zeitraum außerhalb des darstellbaren Bereichs");
    ctx.historieStartTime = begin;
    ctx.historieSpan = uint32_t(difftime(finish, begin));
}

[[noreturn]] static void usage(bool help = false) {
    FILE* out = help ? stdout : stderr;
    fprintf(out, "\n   Usage: e3dcset [-c LadeLeistung] [-d EntladeLeistung] [-e LadungsMenge] [-p Pfad zur Konfigurationsdatei] [-t Pfad zur Tags-Datei]\n");
    fprintf(out, "          e3dcset [-d EntladeLeistung | -a] [-E Reserve]\n");
    fprintf(out, "          e3dcset -r TAG_NAME [-b Geräteindex] [--channel N] [-q | -j] [-p Pfad zur Konfigurationsdatei] [-t Pfad zur Tags-Datei]\n");
    fprintf(out, "          e3dcset -m <Modul-Index> [-p Pfad zur Konfigurationsdatei]\n");
    fprintf(out, "          e3dcset -l [kategorie] | --check-tags [-t Datei]\n");
    fprintf(out, "          e3dcset -H <typ> [-D datum] [-j | --raw | --raw-local] [-p Pfad zur Konfigurationsdatei]\n\n");
    fprintf(out, "   Optionen:\n");
    fprintf(out, "     -h, --help  Diese Hilfe anzeigen\n");
    fprintf(out, "     -c  LadeLeistung in Watt setzen\n");
    fprintf(out, "     -d  EntladeLeistung in Watt setzen\n");
    fprintf(out, "     -e  Manuelle Ladungsmenge in Wh setzen (0 = stoppen)\n");
    fprintf(out, "     -E  Notstromreserve in Wh setzen (Workaround fuer Netzladung)\n");
    fprintf(out, "     -a  Automatik-Modus aktivieren\n");
    fprintf(out, "     -r  Wert abfragen (Tag-Name, Named Tag oder Hex-Wert)\n");
    fprintf(out, "     -i, -b  Geräteindex (0 = erstes Modul, Standard: 0)\n");
    fprintf(out, "     -m  Alle Werte eines Batterie-Moduls anzeigen (Modul-Info-Dump)\n");
    fprintf(out, "     -q  Quiet Mode - nur Wert ausgeben (für Scripting)\n");
    fprintf(out, "     -l  RSCP Tag-Liste anzeigen (0 oder ohne Argument: Übersicht, 1-10 = Kategorie)\n");
    fprintf(out, "     -p  Pfad zur Konfigurationsdatei (Standard: e3dcset.config)\n");
    fprintf(out, "     -t  Pfad zur Tags-Datei (Standard: e3dcset.tags)\n");
    fprintf(out, "     -H  Historische Daten abfragen (day/week/month/year)\n");
    fprintf(out, "     -j  JSON für -H, -r, -m oder --info\n");
    fprintf(out, "     --check-tags  Tag-Datei offline prüfen (optional -t Datei)\n");
    fprintf(out, "     --channel N   Kanal ab 0 (String, Phase, Temperaturfühler oder Zellblock)\n");
    fprintf(out, "     --info  Seriennummer, Produktionsdatum und Softwareversion\n");
    fprintf(out, "     -w, --watch  Messwert wiederholt lesen (nur mit -r)\n");
    fprintf(out, "     --interval N  Wartezeit in Sekunden bei --watch (Standard 5, mindestens 1)\n");
    fprintf(out, "     --raw, --raw-unix  Einzelwerte als CSV mit Unix-Sekunden (nur mit -H)\n");
    fprintf(out, "     --raw-local  Einzelwerte als CSV mit lokaler Zeit (nur mit -H)\n");
    fprintf(out, "     -D  Datum (Format: YYYY-MM-DD oder 'today', Standard: heute)\n\n");
    fprintf(out, "   Hinweis: -r, -m und -H können nicht mit -c, -d, -e, -E oder -a kombiniert werden\n\n");
    fprintf(out, "   Beispiele:\n");
    fprintf(out, "     e3dcset -l                      # Kategorie-Übersicht\n");
    fprintf(out, "     e3dcset -l 1                    # EMS Tags anzeigen\n");
    fprintf(out, "     e3dcset -r EMS_POWER_PV         # PV-Leistung abfragen\n");
    fprintf(out, "     e3dcset -r EMS_BAT_SOC -q       # Batterie-SOC (nur Wert)\n");
    fprintf(out, "     e3dcset -r BAT_REQ_RSOC         # Batterie-SOC Modul 0\n");
    fprintf(out, "     e3dcset -r BAT_REQ_RSOC -i 1    # Batterie-SOC Modul 1\n");
    fprintf(out, "     e3dcset -r BAT_REQ_ASOC -i 0 -q # SOH Modul 0 (quiet)\n");
    fprintf(out, "     e3dcset -m 0                    # Alle Werte von Modul 0\n");
    fprintf(out, "     e3dcset -m 1                    # Alle Werte von Modul 1\n");
    fprintf(out, "     e3dcset -r 0x01000008           # Mit Hex-Wert\n");
    fprintf(out, "     e3dcset -H day                  # Heutige Tagesdaten\n");
    fprintf(out, "     e3dcset -H day -D 2024-11-20    # Tagesdaten vom 20.11.2024\n");
    fprintf(out, "     e3dcset -E 2600                 # Notstromreserve auf 2600 Wh setzen\n");
    fprintf(out, "     e3dcset -E 0                    # Notstromreserve deaktivieren\n");
    fprintf(out, "     e3dcset -t /path/custom.tags -l 1  # Custom Tags-Datei verwenden\n\n");
    exit(help ? EXIT_SUCCESS : EXIT_FAILURE);
}

// Nur feste Schlüsselnamen aus dem Programm ausgeben, nie Inhalte der Datei.
[[noreturn]] static void fieldError(const char* key, const char* reason) {
    if (!key) invalid(reason);
    invalid((std::string(key) + ": " + reason).c_str());
}

static uint32_t number(const char* value, uint32_t limit = UINT32_MAX, bool allowHex = false,
                       const char* key = nullptr) {
    const bool hex = allowHex && !strncasecmp(value, "0x", 2);
    if (hex) value += 2;
    const char* digits = hex ? "0123456789abcdefABCDEF" : "0123456789";
    if (!*value || value[strspn(value, digits)]) fieldError(key, "Ungültige Ganzzahl");
    errno = 0;
    char* end;
    unsigned long n = strtoul(value, &end, hex ? 16 : 10);
    if (errno || *end || n > limit) fieldError(key, "Ganzzahl außerhalb des Wertebereichs");
    return uint32_t(n);
}

static float reserveWh(const char* value) {
    errno = 0;
    char* end;
    float n = strtof(value, &end);
    if (errno || end == value || *end || !std::isfinite(n) || n < 0 ||
        value[strspn(value, "0123456789.")]) invalid("Ungültige Notstromreserve");
    return n;
}

static std::string trim(const std::string& text) {
    size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

template<size_t N>
static void copySetting(char (&target)[N], const char* key, const std::string& value) {
    if (value.empty() || value.size() >= N) fieldError(key, "Konfigurationswert leer oder zu lang");
    memcpy(target, value.c_str(), value.size() + 1);
}

void readConfig(const CommandContext& ctx, Config& cfg, bool& debug) {
    std::ifstream input(ctx.configPath);
    if (!input) invalid("Konfigurationsdatei nicht lesbar");
    std::map<std::string, std::string> settings;
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t pos = line.find('=');
        if (pos == std::string::npos || !pos || line.find('\0') != std::string::npos)
            invalid("Ungültige Konfigurationszeile");
        std::string key = trim(line.substr(0, pos));
        if (settings.count(key)) invalid("Doppelter Konfigurationseintrag");
        settings[key] = trim(line.substr(pos + 1));
    }
    if (input.bad()) invalid("Lesefehler in der Konfiguration");
    const auto integer = [&](const char* key, uint32_t limit) {
        return number(settings[key].c_str(), limit, false, key);
    };
    copySetting(cfg.server_ip, "server_ip", settings["server_ip"]);
    in_addr addr;
    if (inet_pton(AF_INET, cfg.server_ip, &addr) != 1) fieldError("server_ip", "Ungültige IPv4-Adresse");
    cfg.server_port = integer("server_port", 65535);
    if (!cfg.server_port) fieldError("server_port", "Port muss zwischen 1 und 65535 liegen");
    // Keep v3 precedence per field. Empty variables fall back to the file.
    const auto credential = [&](const char* key, const char* variable) -> std::string {
        const char* value = std::getenv(variable);
        return value && *value ? std::string(value) : settings[key];
    };
    copySetting(cfg.e3dc_user, "e3dc_user", credential("e3dc_user", "E3DC_USER"));
    copySetting(cfg.e3dc_password, "e3dc_password", credential("e3dc_password", "E3DC_PASSWORD"));
    copySetting(cfg.aes_password, "aes_password", credential("aes_password", "E3DC_AES_PASSWORD"));
    if (settings.count("debug")) debug = integer("debug", 1);
    if (ctx.setEPReserve && settings.count("MAX_RESERVE") &&
        double(ctx.epReserveWh) > integer("MAX_RESERVE", UINT32_MAX))
        invalid("[-E Wh] überschreitet MAX_RESERVE");
    if (ctx.ladeLeistungGesetzt || ctx.entladeLeistungGesetzt ||
        settings.count("MIN_LEISTUNG") || settings.count("MAX_LEISTUNG")) {
        cfg.MIN_LEISTUNG = integer("MIN_LEISTUNG", UINT32_MAX);
        cfg.MAX_LEISTUNG = integer("MAX_LEISTUNG", UINT32_MAX);
        if (cfg.MIN_LEISTUNG > cfg.MAX_LEISTUNG) invalid("MIN_LEISTUNG größer als MAX_LEISTUNG");
    }
    if (ctx.manuelleSpeicherladung || settings.count("MIN_LADUNGSMENGE") || settings.count("MAX_LADUNGSMENGE")) {
        cfg.MIN_LADUNGSMENGE = integer("MIN_LADUNGSMENGE", UINT32_MAX);
        cfg.MAX_LADUNGSMENGE = integer("MAX_LADUNGSMENGE", UINT32_MAX);
        if (cfg.MIN_LADUNGSMENGE > cfg.MAX_LADUNGSMENGE) invalid("MIN_LADUNGSMENGE größer als MAX_LADUNGSMENGE");
    }
}

void checkArguments(CommandContext& ctx, const Config& cfg){

    const bool control = ctx.leistungAendern || ctx.manuelleSpeicherladung || ctx.setEPReserve;
    const int modes = int(ctx.werteAbfragen) + ctx.modulInfoDump + ctx.historieAbfrage +
                      ctx.systemInfo + control;
    if (modes != 1) invalid("Genau eine Betriebsart angeben");
    // EnergyLink combines a discharge limit or automatic mode with an EP reserve.
    if (ctx.setEPReserve && (ctx.ladeLeistungGesetzt || ctx.manuelleSpeicherladung))
        invalid("-E kann nur mit -d oder -a kombiniert werden");
    if (ctx.rawOutput && !ctx.historieAbfrage) invalid("CSV erfordert -H");
    if (ctx.jsonOutput && (ctx.rawOutput || control || ctx.quietMode))
        invalid("-j nur für Leseabfragen ohne CSV und -q verwenden");
    if (ctx.watch && !ctx.werteAbfragen) invalid("--watch erfordert -r");

    if (ctx.werteAbfragen && ctx.leseTag == 0){
        fprintf(stderr, "[-r] benoetigt einen gueltigen TAG-Wert (z.B. 0x01000001 oder EMS_BAT_SOC)\n\n");
        exit(EXIT_FAILURE);
    }

    if (ctx.quietMode && !ctx.werteAbfragen){
        fprintf(stderr, "[-q] kann nur zusammen mit [-r] verwendet werden\n\n");
        exit(EXIT_FAILURE);
    }

    if (ctx.historieDatum && !ctx.historieAbfrage){
        fprintf(stderr, "[-D] kann nur zusammen mit [-H] verwendet werden\n\n");
        exit(EXIT_FAILURE);
    }

    if (ctx.historieAbfrage && !ctx.historieTyp){
        fprintf(stderr, "[-H] benötigt einen History-Typ (day, week, month, year)\n\n");
        exit(EXIT_FAILURE);
    }

    if (ctx.historieAbfrage && !ctx.historieDatum){
        ctx.historieDatum = "today";
    }

    if (ctx.historieAbfrage) prepareHistory(ctx);

    if (ctx.ladeLeistungGesetzt && (ctx.ladeLeistung < cfg.MIN_LEISTUNG || ctx.ladeLeistung > cfg.MAX_LEISTUNG)){
        fprintf(stderr, "[-c Watt] muss zwischen %u und %u liegen\n\n", cfg.MIN_LEISTUNG, cfg.MAX_LEISTUNG);
        exit(EXIT_FAILURE);
    }

    if (ctx.entladeLeistungGesetzt && (ctx.entladeLeistung < cfg.MIN_LEISTUNG || ctx.entladeLeistung > cfg.MAX_LEISTUNG)){
        fprintf(stderr, "[-d Watt] muss zwischen %u und %u liegen\n\n", cfg.MIN_LEISTUNG, cfg.MAX_LEISTUNG);
        exit(EXIT_FAILURE);
    }

    if (ctx.automatischLeistungEinstellen && (ctx.entladeLeistungGesetzt || ctx.ladeLeistungGesetzt)){
        fprintf(stderr, "bei Lade/Entladeleistung Automatik [-a] duerfen [-c Watt] und [-d Watt] nicht gesetzt sein\n\n");
        exit(EXIT_FAILURE);
    }

    if (ctx.manuelleSpeicherladung && (ctx.ladungsMenge < cfg.MIN_LADUNGSMENGE || ctx.ladungsMenge > cfg.MAX_LADUNGSMENGE)){
        fprintf(stderr, "Fuer die manuelle Speicherladung muss der angegebene Wert zwischen %uWh und %uWh liegen\n\n",cfg.MIN_LADUNGSMENGE,cfg.MAX_LADUNGSMENGE);
        exit(EXIT_FAILURE);
    }

}

void parseArguments(int argc, char** argv, CommandContext& ctx) {
    if (argc == 1) usage();

    static const option longOptions[] = {
        {"check-tags", no_argument, nullptr, 1005},
        {"channel", required_argument, nullptr, 1006},
        {"raw", no_argument, nullptr, 1000},
        {"raw-unix", no_argument, nullptr, 1001},
        {"raw-local", no_argument, nullptr, 1002},
        {"info", no_argument, nullptr, 1003},
        {"help", no_argument, nullptr, 'h'},
        {"watch", no_argument, nullptr, 'w'},
        {"interval", required_argument, nullptr, 1004},
        {nullptr, 0, nullptr, 0}
    };
    int opt;
    std::set<int> seen;
    while ((opt = getopt_long(argc, argv, "c:d:e:E:ap:r:i:b:m:qljwht:H:D:", longOptions, nullptr)) != -1) {
        if (!seen.insert(opt).second) invalid("Option mehrfach angegeben");
        switch (opt) {
        case 1005:
                ctx.checkTags = true;
                break;
        case 1006:
                ctx.channelSpecified = true;
                ctx.channel = number(optarg, UINT16_MAX);
                break;
        case 1000:
        case 1001:
        case 1002:
                if (ctx.rawOutput) invalid("Nur ein CSV-Format angeben");
                ctx.unixTimestamp = opt != 1002;
                ctx.rawOutput = true;
                break;
        case 1003:
                ctx.systemInfo = true;
                break;
        case 1004:
                ctx.watchInterval = number(optarg);
                if (!ctx.watchInterval) invalid("--interval muss positiv sein");
                break;
        case 'h':
                usage(true);
        case 'w':
                ctx.watch = true;
                break;
        case 'j':
                ctx.jsonOutput = true;
                break;
        case 'c':
                ctx.leistungAendern = true;
                ctx.ladeLeistungGesetzt = true;
                ctx.ladeLeistung = number(optarg);
                break;
        case 'd':
                ctx.leistungAendern = true;
                ctx.entladeLeistungGesetzt = true;
                ctx.entladeLeistung = number(optarg);
                break;
        case 'e':
                ctx.manuelleSpeicherladung = true;
                ctx.ladungsMenge = number(optarg);
                break;
        case 'E':
                ctx.setEPReserve = true;
                ctx.epReserveWh = reserveWh(optarg);
                break;
        case 'a':
                ctx.leistungAendern = true;
                ctx.automatischLeistungEinstellen = true;
                break;
        case 'p':
                ctx.configPath = optarg;
                break;
        case 't':
                ctx.explicitTags = true;
                ctx.tagfilePath = optarg;
                break;
        case 'H':
                ctx.historieAbfrage = true;
                ctx.historieTyp = optarg;
                if (strcmp(optarg, "day") != 0 && strcmp(optarg, "week") != 0 &&
                    strcmp(optarg, "month") != 0 && strcmp(optarg, "year") != 0) {
                    fprintf(stderr, "Fehler: Ungültiger History-Typ '%s'\n", optarg);
                    fprintf(stderr, "Gültige Typen: day, week, month, year\n");
                    exit(EXIT_FAILURE);
                }
                break;
        case 'D':
                ctx.historieDatum = optarg;
                break;
        case 'r':
                ctx.werteAbfragen = true;
                if (optarg[0] >= '0' && optarg[0] <= '9') {
                    // Hex-Wert direkt parsen
                    ctx.leseTag = number(optarg, UINT32_MAX, true);
                } else {
                    // Tag-Namen speichern für spätere Konvertierung (nach loadTagsFile)
                    ctx.tagName = optarg;
                }
                break;
        case 'i':
        case 'b':
                if (ctx.indexSpecified) invalid("Index mehrfach angegeben");
                ctx.indexSpecified = true;
                ctx.batIndex = number(optarg, UINT16_MAX);
                break;
        case 'm':
                ctx.modulInfoDump = true;
                ctx.batIndex = number(optarg, UINT16_MAX);
                break;
        case 'q':
                ctx.quietMode = true;
                break;
        case 'l':
                ctx.listTags = true;
                // Prüfe nächstes Argument als optional Kategorie
                if (optind < argc && argv[optind][0] >= '0' && argv[optind][0] <= '9') {
                    ctx.listCategory = number(argv[optind++], CATEGORY_MAX - 1);
                } else {
                    // Keine Kategorie angegeben → Übersicht
                    ctx.listCategory = 0;
                }
                break;
        default:
                usage();

        }
    }

    if (ctx.checkTags && seen.size() != 1 + seen.count('t')) invalid("--check-tags erlaubt nur -t");
    if (ctx.channelSpecified && !ctx.werteAbfragen) invalid("--channel erfordert -r");
    if (seen.count(1004) && !ctx.watch) invalid("--interval erfordert --watch");
    if (ctx.indexSpecified && !ctx.werteAbfragen) invalid("-i oder -b erfordert -r");
    if (optind < argc){
        usage();
    }

}
