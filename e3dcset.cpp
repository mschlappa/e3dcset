#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <strings.h>
#include <time.h>
#include <cmath>
#include "Input.h"
#include "TagFile.h"
#include "ReadQuery.h"
#include "JsonOutput.h"
#include <map>
#include <set>
#include <string>
#include <vector>
#include "RscpProtocol.h"
#include "RscpTags.h"
#include "SocketConnection.h"
#include "AES.h"

#define DEBUG(...)do { if (debug) fprintf(stderr, __VA_ARGS__); } while (0)

#define AES_KEY_SIZE    32
#define AES_BLOCK_SIZE  32

static int iSocket = -1;
static int iAuthenticated = 0;

static AES aesEncrypter;
static AES aesDecrypter;

static uint8_t ucEncryptionIV[AES_BLOCK_SIZE];
static uint8_t ucDecryptionIV[AES_BLOCK_SIZE];

static Config e3dc_config;

static bool debug = false;

// Globale Command Context Instanz
static CommandContext g_ctx;
static json::Output output;

static TagFile tagFile;
using Tags = std::set<uint32_t>;

static int createRequest(SRscpFrameBuffer* frameBuffer, Tags& expected, bool verifyPower) {
    int status = RSCP::OK;
    RscpProtocol protocol;
    SRscpValue rootValue = {};
    // The root container is create with the TAG ID 0 which is not used by any device.
    protocol.createContainerValue(&rootValue, 0);

    //---------------------------------------------------------------------------------------------------------
    // Create a request frame
    //---------------------------------------------------------------------------------------------------------
    if(iAuthenticated == 0){
        expected.insert(TAG_RSCP_AUTHENTICATION);
        DEBUG("Request authentication\n");
        // authentication request
        SRscpValue authenContainer;
        protocol.createContainerValue(&authenContainer, TAG_RSCP_REQ_AUTHENTICATION);
        if (status == RSCP::OK) status = protocol.appendValue(&authenContainer, TAG_RSCP_AUTHENTICATION_USER, e3dc_config.e3dc_user);
        if (status == RSCP::OK) status = protocol.appendValue(&authenContainer, TAG_RSCP_AUTHENTICATION_PASSWORD, e3dc_config.e3dc_password);
        // append sub-container to root container
        if (status == RSCP::OK) status = protocol.appendValue(&rootValue, authenContainer);
        // free memory of sub-container as it is now copied to rootValue
        protocol.destroyValueData(authenContainer);

    } else if (verifyPower) {
        // Nach einer Statusquittung nur lesen, auch bei kombinierten Befehlen.
        expected.insert(TAG_EMS_GET_POWER_SETTINGS);
        status = protocol.appendValue(&rootValue, TAG_EMS_REQ_GET_POWER_SETTINGS);
    }else{

        if (g_ctx.systemInfo) {
            for (uint32_t tag : {TAG_INFO_REQ_SERIAL_NUMBER, TAG_INFO_REQ_PRODUCTION_DATE, TAG_INFO_REQ_SW_RELEASE}) {
                expected.insert(tag | ResponseBit);
                if (status == RSCP::OK) status = protocol.appendValue(&rootValue, tag);
            }
        }

        if (g_ctx.werteAbfragen) {
            expected.insert(query::expected(g_ctx.leseTag));
            if (status == RSCP::OK) status = query::append(protocol, rootValue, g_ctx);
        }

        if (g_ctx.modulInfoDump){
                expected.insert(TAG_BAT_DATA);
                SRscpValue batContainer;
                protocol.createContainerValue(&batContainer, TAG_BAT_REQ_DATA);
                if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_INDEX, g_ctx.batIndex);

                if (g_ctx.isFirstModuleDumpRequest) {
                    // FIRST REQUEST: Get battery-level data + DCB_COUNT
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_RSOC);           // Relativer SOC
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_ASOC);           // Absoluter SOC / SOH
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_CHARGE_CYCLES);  // Ladezyklen
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_CURRENT);        // Strom
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_MODULE_VOLTAGE); // Modulspannung
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_MAX_BAT_VOLTAGE);// Max. Spannung
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_STATUS_CODE);    // Statuscode
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_ERROR_CODE);     // Fehlercode
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_DCB_COUNT);      // Anzahl DCBs - CRITICAL!
                } else {
                    // SUBSEQUENT REQUESTS: Get specific DCB data
                    if (status == RSCP::OK) status = protocol.appendValue(&batContainer, TAG_BAT_REQ_DCB_INFO, (uint8_t)g_ctx.currentDCBIndex);
                }

                if (status == RSCP::OK) status = protocol.appendValue(&rootValue, batContainer);
                protocol.destroyValueData(batContainer);
        }

        if (g_ctx.historieAbfrage){
                DEBUG("Anfrage Historie: Typ=%s, Datum=%s\n",
                      g_ctx.historieTyp, g_ctx.historieDatum);

                // Determine which history tag to use based on type and set appropriate interval and span
                uint32_t historyTag;
                if (strcmp(g_ctx.historieTyp, "day") == 0) {
                    historyTag = TAG_DB_REQ_HISTORY_DATA_DAY;
                    g_ctx.historieInterval = HISTORY_INTERVAL_DAY;
                } else if (strcmp(g_ctx.historieTyp, "week") == 0) {
                    historyTag = TAG_DB_REQ_HISTORY_DATA_WEEK;
                    g_ctx.historieInterval = HISTORY_INTERVAL_WEEK;
                } else if (strcmp(g_ctx.historieTyp, "month") == 0) {
                    historyTag = TAG_DB_REQ_HISTORY_DATA_MONTH;
                    g_ctx.historieInterval = HISTORY_INTERVAL_MONTH;
                } else if (strcmp(g_ctx.historieTyp, "year") == 0) {
                    historyTag = TAG_DB_REQ_HISTORY_DATA_YEAR;
                    g_ctx.historieInterval = HISTORY_INTERVAL_YEAR;
                } else {
                    fprintf(stderr, "FEHLER: Unbekannter History-Typ: %s\n", g_ctx.historieTyp);
                    exit(EXIT_FAILURE);
                }


                expected.insert(historyTag | ResponseBit);
                // Create DB_REQ_HISTORY container
                SRscpValue historyContainer;
                protocol.createContainerValue(&historyContainer, historyTag);
                if (status == RSCP::OK) status = protocol.appendValue(&historyContainer, TAG_DB_REQ_HISTORY_TIME_START, (uint64_t)g_ctx.historieStartTime);
                if (status == RSCP::OK) status = protocol.appendValue(&historyContainer, TAG_DB_REQ_HISTORY_TIME_INTERVAL, g_ctx.historieInterval);
                if (status == RSCP::OK) status = protocol.appendValue(&historyContainer, TAG_DB_REQ_HISTORY_TIME_SPAN, g_ctx.historieSpan);

                // Append history container to root
                if (status == RSCP::OK) status = protocol.appendValue(&rootValue, historyContainer);
                protocol.destroyValueData(historyContainer);
        }

        if (g_ctx.manuelleSpeicherladung){
            expected.insert(TAG_EMS_START_MANUAL_CHARGE);
                DEBUG("Sende TAG_EMS_REQ_START_MANUAL_CHARGE (0x%08X) mit Ladungsmenge: %u Wh\n",
                      TAG_EMS_REQ_START_MANUAL_CHARGE, g_ctx.ladungsMenge);
                if (g_ctx.ladungsMenge == 0) {
                    DEBUG("  -> Anforderung: Manuelles Laden STOPPEN\n");
                } else {
                    DEBUG("  -> Anforderung: Manuelles Laden STARTEN mit %u Wh\n", g_ctx.ladungsMenge);
                }
                if (status == RSCP::OK) status = protocol.appendValue(&rootValue, TAG_EMS_REQ_START_MANUAL_CHARGE, g_ctx.ladungsMenge);
        }

        if (g_ctx.leistungAendern){
            expected.insert(TAG_EMS_SET_POWER_SETTINGS);

                SRscpValue PMContainer;
                protocol.createContainerValue(&PMContainer, TAG_EMS_REQ_SET_POWER_SETTINGS);

            if (g_ctx.automatischLeistungEinstellen){

              printf("Setze Lade-/EntladeLeistung auf Automatik\n");
              if (status == RSCP::OK) status = protocol.appendValue(&PMContainer, TAG_EMS_POWER_LIMITS_USED, false);

            }

            if (g_ctx.ladeLeistungGesetzt || g_ctx.entladeLeistungGesetzt){

              if (status == RSCP::OK) status = protocol.appendValue(&PMContainer, TAG_EMS_POWER_LIMITS_USED, true);

              if (g_ctx.ladeLeistungGesetzt){

                printf("Setze LadeLeistung auf %uW\n",g_ctx.ladeLeistung);
                if (status == RSCP::OK) status = protocol.appendValue(&PMContainer, TAG_EMS_MAX_CHARGE_POWER, g_ctx.ladeLeistung);

              }

              if (g_ctx.entladeLeistungGesetzt){

                printf("Setze EntladeLeistung auf %uW\n",g_ctx.entladeLeistung);
                if (status == RSCP::OK) status = protocol.appendValue(&PMContainer, TAG_EMS_MAX_DISCHARGE_POWER, g_ctx.entladeLeistung);

              }

            }

                // append sub-container to root container
            if (status == RSCP::OK) status = protocol.appendValue(&rootValue, PMContainer);
            // free memory of sub-container as it is now copied to rootValue
            protocol.destroyValueData(PMContainer);

        }

        if (g_ctx.setEPReserve){
            expected.insert(TAG_EP_SET_EP_RESERVE);
                DEBUG("Sende TAG_EP_REQ_SET_EP_RESERVE (0x%08X) mit Reserve: %.0f Wh\n",
                      TAG_EP_REQ_SET_EP_RESERVE, g_ctx.epReserveWh);

                // Create EP_REQ_SET_EP_RESERVE container
                SRscpValue epContainer;
                protocol.createContainerValue(&epContainer, TAG_EP_REQ_SET_EP_RESERVE);

                // Add parameter index (always 0 for main parameter)
                if (status == RSCP::OK) status = protocol.appendValue(&epContainer, TAG_EP_PARAM_INDEX, (uint8_t)0);

                // Add reserve energy value in Wh
                if (status == RSCP::OK) status = protocol.appendValue(&epContainer, TAG_EP_PARAM_EP_RESERVE_ENERGY, g_ctx.epReserveWh);

                // Append container to root
                if (status == RSCP::OK) status = protocol.appendValue(&rootValue, epContainer);
                protocol.destroyValueData(epContainer);

                printf("Setze Notstromreserve auf %.0f Wh\n", g_ctx.epReserveWh);
        }

    }

    if (status == RSCP::OK)
        status = protocol.createFrameAsBuffer(frameBuffer, rootValue.data, rootValue.length, true);
    protocol.destroyValueData(rootValue);
    return status;
}

// Format millisecond Unix epoch timestamp to human-readable string
std::string formatTimestamp(uint64_t milliseconds) {
    time_t seconds = milliseconds / 1000;
    struct tm timeinfo = {};
    if (!localtime_r(&seconds, &timeinfo)) return "N/A";

    char buffer[64];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeinfo);

    return std::string(buffer);
}

// Unified value formatter - eliminiert Code-Duplikation in Response-Handling
void printFormattedValue(uint32_t tag, const char* valueStr, int64_t numericValue) {
    if (g_ctx.quietMode) {
        printf("%s\n", valueStr);
    } else {
        const char* interp = tagFile.interpret(tag, numericValue);
        if (interp) {
            printf("%s (%s)\n", valueStr, interp);
        } else {
            printf("%s\n", valueStr);
        }
    }
}

static bool printDCB(RscpProtocol* protocol, SRscpValue* container) {
    auto values = protocol->getValueAsContainer(container);
    std::map<uint8_t, std::vector<std::pair<uint32_t, SRscpValue>>> dcbData;
    int index = -1;
    bool matched = false;
    for (const auto& value : values) {
        uint32_t tag = value.tag;
        if (tag == TAG_BAT_DCB_INDEX) {
            // S10 returns Int32 even though the requested block number is a byte.
            if (value.dataType == RSCP::eTypeInt32)
                index = protocol->getValueAsInt32(&value);
            else if (value.dataType == RSCP::eTypeUChar8)
                index = protocol->getValueAsUChar8(&value);
            else
                index = -1;
            if (index < 0 || index >= g_ctx.totalDCBs) {
                protocol->destroyValueData(values);
                return false;
            }
            matched |= index == g_ctx.currentDCBIndex;
        } else if (index >= 0 && (tag & 0xFFF00000) == 0x03800000) {
            dcbData[index].push_back(std::make_pair(tag, value));
        }
    }
    // Print grouped DCB data (only if NOT in quiet mode)
    if (matched && g_ctx.jsonOutput) {
        json::Object block;
        block.add("index", std::to_string(g_ctx.currentDCBIndex));
        for (const auto& pair : dcbData[g_ctx.currentDCBIndex]) {
            const auto& value = pair.second;
            if (pair.first == TAG_BAT_DCB_LAST_MESSAGE_TIMESTAMP && value.dataType == RSCP::eTypeUInt64)
                block.text(json::moduleKey(pair.first), formatTimestamp(protocol->getValueAsUInt64(&value)));
            else
                block.add(json::moduleKey(pair.first), json::scalar(*protocol, value));
        }
        output.blocks[g_ctx.currentDCBIndex] = block;
    } else if (matched && !g_ctx.quietMode) {
        for (auto& dcbPair : dcbData) {
            printf("Zellblock #%u\n", dcbPair.first);
            for (auto& tagValuePair : dcbPair.second) {
                const char* label = tagFile.description(tagValuePair.first);
                if (label) {
                    printf("%s\n", label);
                } else {
                    printf("Tag 0x%08X:\n", tagValuePair.first);
                }

                // Formatiere Wert mit 2 Leerzeichen Abstand
                switch(tagValuePair.second.dataType) {
                    case RSCP::eTypeBool:
                        printf("  %s\n", protocol->getValueAsBool(&tagValuePair.second) ? "true" : "false");
                        break;
                    case RSCP::eTypeChar8:
                        printf("  %d\n", protocol->getValueAsChar8(&tagValuePair.second));
                        break;
                    case RSCP::eTypeUChar8:
                        printf("  %u\n", protocol->getValueAsUChar8(&tagValuePair.second));
                        break;
                    case RSCP::eTypeInt16:
                        printf("  %d\n", protocol->getValueAsInt16(&tagValuePair.second));
                        break;
                    case RSCP::eTypeUInt16:
                        printf("  %u\n", protocol->getValueAsUInt16(&tagValuePair.second));
                        break;
                    case RSCP::eTypeInt32:
                        printf("  %d\n", protocol->getValueAsInt32(&tagValuePair.second));
                        break;
                    case RSCP::eTypeUInt32:
                        printf("  %u\n", protocol->getValueAsUInt32(&tagValuePair.second));
                        break;
                    case RSCP::eTypeInt64:
                        printf("  %lld\n", (long long)protocol->getValueAsInt64(&tagValuePair.second));
                        break;
                    case RSCP::eTypeUInt64: {
                        uint64_t value = protocol->getValueAsUInt64(&tagValuePair.second);
                        // Special formatting for timestamp tags
                        if (tagValuePair.first == TAG_BAT_DCB_LAST_MESSAGE_TIMESTAMP) {
                            std::string formatted = formatTimestamp(value);
                            printf("  %s\n", formatted.c_str());
                        } else {
                            printf("  %llu\n", (unsigned long long)value);
                        }
                        break;
                    }
                    case RSCP::eTypeFloat32:
                        printf("  %.2f\n", protocol->getValueAsFloat32(&tagValuePair.second));
                        break;
                    case RSCP::eTypeDouble64:
                        printf("  %.4f\n", protocol->getValueAsDouble64(&tagValuePair.second));
                        break;
                    case RSCP::eTypeString: {
                        std::string str = protocol->getValueAsString(&tagValuePair.second);
                        if (str.empty()) {
                            printf("  (leer)\n");
                        } else {
                            printf("  %s\n", str.c_str());
                        }
                        break;
                    }
                    case RSCP::eTypeBitfield: {
                        printf("  %s\n", json::bitfield(tagValuePair.second, 0).c_str());
                        break;
                    }
                    case RSCP::eTypeByteArray: {
                        // ByteArray als Hex ausgeben
                        printf("  0x");
                        for (uint16_t k = 0; k < tagValuePair.second.length; k++) {
                            printf("%02X", tagValuePair.second.data[k]);
                        }
                        printf("\n");
                        break;
                    }
                    default:
                        printf("  (Typ %d)\n", tagValuePair.second.dataType);
                        break;
                }
            }
            printf("\n");
        }
    }

    protocol->destroyValueData(values);
    return matched;
}

static const char* errorDescription(uint32_t code) {
    switch (code) {
        case RSCP_ERR_NOT_HANDLED: return "nicht verarbeitet";
        case RSCP_ERR_ACCESS_DENIED: return "Zugriff verweigert";
        case RSCP_ERR_FORMAT: return "ungültiges Format";
        case RSCP_ERR_AGAIN: return "vorübergehend nicht möglich";
        case RSCP_ERR_OUT_OF_BOUNDS: return "außerhalb des Wertebereichs";
        case RSCP_ERR_NOT_AVAILABLE: return "nicht verfügbar";
        case RSCP_ERR_UNKNOWN_TAG: return "unbekannter Tag";
        case RSCP_ERR_ALREADY_IN_USE: return "bereits in Verwendung";
        default: return "unbekannter Fehler";
    }
}

// Check all nested errors before printing any measurements from this frame.
struct SpecStatus { bool missing = false, usable = false; };

static bool validResponse(RscpProtocol& protocol, const SRscpValue& value, unsigned depth = 0,
                          SpecStatus* specs = nullptr) {
    // Limit partial results strictly to GET_SYS_SPECS -> SYS_SPEC -> VALUE_INT.
    SpecStatus state;
    if (depth == 0 && g_ctx.werteAbfragen && g_ctx.leseTag == TAG_EMS_REQ_GET_SYS_SPECS &&
        value.tag == TAG_EMS_GET_SYS_SPECS) specs = &state;
    if (depth == 1 && value.tag != TAG_EMS_SYS_SPEC) specs = nullptr;
    if (specs && depth == 2) {
        if (value.tag == TAG_EMS_SYS_SPEC_VALUE_INT && value.dataType == RSCP::eTypeError &&
            value.length == 4 && protocol.getValueAsUInt32(&value) == RSCP_ERR_NOT_AVAILABLE) {
            specs->missing = true;
            return true;
        }
        if ((value.tag == TAG_EMS_SYS_SPEC_VALUE_INT && value.dataType == RSCP::eTypeInt32) ||
            (value.tag == TAG_EMS_SYS_SPEC_VALUE_STRING && value.dataType == RSCP::eTypeString && value.length))
            specs->usable = true;
    }
    static_assert(sizeof(SRscpTimestamp) == 12, "RSCP timestamp wire size");
    if (value.dataType == RSCP::eTypeBitfield) return value.length > 0;
    if (value.dataType == RSCP::eTypeError) {
        if (value.length != 4) {
            fprintf(stderr, "Fehler: Tag 0x%08X, Fehlercode mit Länge %u\n", value.tag, unsigned(value.length));
            return false;
        }
        uint32_t code = protocol.getValueAsUInt32(&value);
        fprintf(stderr, "Fehler: Tag 0x%08X, Code %u (%s)\n", value.tag, code, errorDescription(code));
        return false;
    }
    if (value.dataType == RSCP::eTypeBool) return value.length == 1 && value.data[0] <= 1;
    if (value.dataType != RSCP::eTypeContainer) {
        switch (value.dataType) {
            case RSCP::eTypeChar8: case RSCP::eTypeUChar8: return value.length == 1;
            case RSCP::eTypeInt16: case RSCP::eTypeUInt16: return value.length == 2;
            case RSCP::eTypeInt32: case RSCP::eTypeUInt32: return value.length == 4;
            case RSCP::eTypeInt64: case RSCP::eTypeUInt64: return value.length == 8;
            case RSCP::eTypeFloat32:
                return value.length == 4 && std::isfinite(protocol.getValueAsFloat32(&value));
            case RSCP::eTypeDouble64:
                return value.length == 8 && std::isfinite(protocol.getValueAsDouble64(&value));
            case RSCP::eTypeTimestamp: return value.length == sizeof(SRscpTimestamp);
            default: return true;
        }
    }
    if (depth >= 16) return false;
    std::vector<SRscpValue> children;
    if (protocol.parseData(value.data, value.length, children) < 0) return false;
    bool valid = true;
    for (const auto& child : children) {
        // Das S10 liefert bei einzelnen Intervallen NaN für den nicht
        // ausgegebenen Eigenverbrauchsanteil. Energiewerte bleiben strikt.
        if (g_ctx.historieAbfrage && depth == 1 && value.tag == TAG_DB_VALUE_CONTAINER &&
            child.tag == TAG_DB_CONSUMED_PRODUCTION && child.dataType == RSCP::eTypeFloat32 &&
            child.length == sizeof(float) && std::isnan(protocol.getValueAsFloat32(&child))) continue;
        if (!validResponse(protocol, child, depth + 1, specs)) {
            valid = false;
            break;
        }
    }
    protocol.destroyValueData(children);
    if (valid && state.missing) {
        if (!state.usable) {
            fprintf(stderr, "Keine verwertbaren Systemspezifikationen verfügbar.\n");
            return false;
        }
        fprintf(stderr, "Teilantwort: Mindestens eine Systemspezifikation fehlt (Code 6).\n");
    }
    return valid;
}

// Nur ein vollständiges GET mit noch abweichenden Werten darf wiederholt werden.
static constexpr int PowerPending = 1;

static int handleResponseValue(RscpProtocol *protocol, SRscpValue *response) {
    if (g_ctx.systemInfo && response->tag != TAG_RSCP_AUTHENTICATION) {
        const char* key;
        const char* label;
        switch (response->tag) {
            case TAG_INFO_SERIAL_NUMBER: key = "serial_number"; label = "Seriennummer"; break;
            case TAG_INFO_PRODUCTION_DATE: key = "production_date"; label = "Produktionsdatum"; break;
            case TAG_INFO_SW_RELEASE: key = "sw_release"; label = "Softwareversion"; break;
            default: return -1;
        }
        std::string text = protocol->getValueAsString(response);
        if (g_ctx.jsonOutput) output.info.text(key, text);
        else printf("%-18s%s\n", (std::string(label) + ":").c_str(), text.c_str());
        return 0;
    }
    if (g_ctx.werteAbfragen && response->tag != TAG_RSCP_AUTHENTICATION) {
        const auto id = g_ctx.leseTag;
        const char* description = tagFile.description(id);
        if ((id == TAG_EP_REQ_EP_RESERVE || id == TAG_EMS_REQ_GET_SYS_SPECS) &&
            (response->dataType != RSCP::eTypeContainer || !response->length)) return -1;
        if (g_ctx.jsonOutput) {
            output.result = (id >> 24) == 0x03 ? json::scalar(*protocol, *response)
                : json::reading(*protocol, *response, description);
            return output.result == "null" ? -1 : 0;
        }
        if (response->dataType == RSCP::eTypeContainer) {
            if (!g_ctx.quietMode && description) printf("%s\n", description);
            printf("%s\n", json::scalar(*protocol, *response).c_str());
            return 0;
        }
    }
    // check the SRscpValue TAG to detect which response it is
    switch(response->tag){
    case TAG_RSCP_AUTHENTICATION: {
        // It is possible to check the response->dataType value to detect correct data type
        // and call the correct function. If data type is known,
        // the correct function can be called directly like in this case.
        uint8_t ucAccessLevel = protocol->getValueAsUChar8(response);
        if (response->dataType != RSCP::eTypeUChar8 || response->length != 1 || !ucAccessLevel) {
            fprintf(stderr, "Authentifizierung abgelehnt oder ungültig.\n");
            return -1;
        }
        iAuthenticated = 1;
        DEBUG("RSCP authentication level %i\n", ucAccessLevel);
        break;
    }
    case TAG_EMS_START_MANUAL_CHARGE: {
        DEBUG("Empfange TAG_EMS_START_MANUAL_CHARGE (0x%08X) Response\n", response->tag);
        DEBUG("  Response DataType: %d\n", response->dataType);

        bool result = response->dataType == RSCP::eTypeBool && response->length == 1 &&
                      protocol->getValueAsBool(response);
        DEBUG("  Response Wert (Bool): %s\n", result ? "true (akzeptiert)" : "false (abgelehnt)");

        if (result){
                if (g_ctx.ladungsMenge == 0){
                        printf("Manuelles Laden gestoppt\n");
                        DEBUG("  -> Erfolgreich: Ladevorgang wurde gestoppt\n");
                }else{
                        printf("Manuelles Laden gestartet\n");
                        DEBUG("  -> Erfolgreich: Ladevorgang mit %u Wh gestartet\n", g_ctx.ladungsMenge);
                }
        }else{
                fprintf(stderr, "Manuelles Laden abgelehnt.\n");
                return -1;
        }
        break;
    }
    case TAG_EP_EP_RESERVE:
    case TAG_EP_SET_EP_RESERVE: {
        DEBUG("Empfange EP Reserve Response (0x%08X)\n", response->tag);

        // Response is a container with the set values
        std::vector<SRscpValue> epData = protocol->getValueAsContainer(response);
        bool hasEnergy = false;
        float reserveWh = 0.0f;
        float reservePercent = 0.0f;

        for(size_t i = 0; i < epData.size(); i++){
            switch(epData[i].tag){
                case TAG_EP_PARAM_EP_RESERVE_ENERGY:
                    hasEnergy = epData[i].dataType == RSCP::eTypeFloat32 && epData[i].length == sizeof(float);
                    reserveWh = protocol->getValueAsFloat32(&epData[i]);
                    break;
                case TAG_EP_PARAM_EP_RESERVE:
                    reservePercent = protocol->getValueAsFloat32(&epData[i]);
                    break;
            }
            protocol->destroyValueData(epData[i]);
        }

        if (g_ctx.setEPReserve && (!hasEnergy || !std::isfinite(reserveWh) ||
            std::fabs(reserveWh - g_ctx.epReserveWh) > 0.5f)) {
            fprintf(stderr, "Notstromreserve nicht bestätigt.\n");
            return -1;
        }
        printf("Notstromreserve gesetzt: %.0f Wh (%.1f%%)\n", reserveWh, reservePercent);
        break;
    }
    case TAG_EMS_POWER_PV: {    // response for TAG_EMS_REQ_POWER_PV
        int32_t iPower = protocol->getValueAsInt32(response);
        if (g_ctx.quietMode) {
            printf("%i\n", iPower);
        } else {
            printf("EMS PV power is %i W\n", iPower);
        }
        break;
    }
    case TAG_EMS_POWER_BAT: {    // response for TAG_EMS_REQ_POWER_BAT
        int32_t iPower = protocol->getValueAsInt32(response);
        if (g_ctx.quietMode) {
            printf("%i\n", iPower);
        } else {
            printf("EMS BAT power is %i W\n", iPower);
        }
        break;
    }
    case TAG_EMS_POWER_HOME: {    // response for TAG_EMS_REQ_POWER_HOME
        int32_t iPower = protocol->getValueAsInt32(response);
        if (g_ctx.quietMode) {
            printf("%i\n", iPower);
        } else {
            printf("EMS house power is %i W\n", iPower);
        }
        break;
    }
    case TAG_EMS_POWER_GRID: {    // response for TAG_EMS_REQ_POWER_GRID
        int32_t iPower = protocol->getValueAsInt32(response);
        if (g_ctx.quietMode) {
            printf("%i\n", iPower);
        } else {
            printf("EMS grid power is %i W\n", iPower);
        }
        break;
    }
    case TAG_EMS_POWER_ADD: {    // response for TAG_EMS_REQ_POWER_ADD
        int32_t iPower = protocol->getValueAsInt32(response);
        if (g_ctx.quietMode) {
            printf("%i\n", iPower);
        } else {
            printf("EMS add power meter power is %i W\n", iPower);
        }
        break;
    }
    case TAG_BAT_DATA: {        // response for TAG_BAT_REQ_DATA
        std::vector<SRscpValue> batteryData = protocol->getValueAsContainer(response);

        if (!query::hasIndex(*protocol, batteryData, TAG_BAT_INDEX, g_ctx.batIndex)) {
            protocol->destroyValueData(batteryData);
            fprintf(stderr, "Batteriemodul-Index fehlt oder ist ungültig.\n");
            return -1;
        }
        bool receivedDCBData = false;
        bool receivedCount = false;

        // Print header for module info dump (only on first call for this module)
        if (g_ctx.modulInfoDump && !g_ctx.jsonOutput && g_ctx.isFirstModuleDumpRequest) {
            printf("Batterie Modul %u:\n", g_ctx.batIndex);
        }

        for(size_t i = 0; i < batteryData.size(); ++i) {
            // Skip BAT_INDEX in output (BAT_DCB_INFO is handled in container case)
            if (batteryData[i].tag == TAG_BAT_INDEX) {
                continue;
            }

            // Special handling for DCB_COUNT in module dump mode
            if (batteryData[i].tag == TAG_BAT_DCB_COUNT && g_ctx.modulInfoDump &&
                g_ctx.isFirstModuleDumpRequest && batteryData[i].dataType == RSCP::eTypeUChar8) {
                receivedCount = true;
                uint8_t dcbCount = protocol->getValueAsUChar8(&batteryData[i]);
                g_ctx.totalDCBs = dcbCount;

                // If we have DCBs and this is the first request, set up the multi-request loop
                if (dcbCount > 0 && g_ctx.isFirstModuleDumpRequest) {
                    g_ctx.needMoreDCBRequests = true;
                    g_ctx.currentDCBIndex = 0;
                    g_ctx.isFirstModuleDumpRequest = false;
                } else if (dcbCount == 0) {
                    // No DCBs - reset state
                    g_ctx.needMoreDCBRequests = false;
                    g_ctx.isFirstModuleDumpRequest = true;
                }
                // Continue to print DCB_COUNT in output
            }

            auto& field = batteryData[i];
            if (field.tag == TAG_BAT_DCB_INFO) {
                receivedDCBData = printDCB(protocol, &field) || receivedDCBData;
            } else if (g_ctx.jsonOutput) {
                output.battery.add(json::moduleKey(field.tag), json::scalar(*protocol, field));
            } else {
                const char* label = tagFile.description(field.tag);
                if (label) printf("%s\n", label);
                else printf("Tag 0x%08X:\n", field.tag);
                printf("  ");
                if (field.dataType == RSCP::eTypeString) {
                    printf("%s\n", protocol->getValueAsString(&field).c_str());
                } else {
                    auto text = json::scalar(*protocol, field);
                    char* end;
                    double number = std::strtod(text.c_str(), &end);
                    if (end != text.c_str() && !*end && std::fabs(number) < std::ldexp(1.0, 63))
                        printFormattedValue(field.tag, text.c_str(), std::llround(number));
                    else printf("%s\n", text.c_str());
                }
            }
        }
        protocol->destroyValueData(batteryData);
        if (g_ctx.modulInfoDump && !receivedDCBData && !receivedCount) {
            fprintf(stderr, "DCB-Anzahl oder angeforderter Zellblock fehlt.\n");
            return -1;
        }
        break;
    }
    case TAG_BAT_DCB_INFO: {
        if (g_ctx.modulInfoDump && !printDCB(protocol, response)) return -1;
        break;
    }

    case TAG_EMS_SET_POWER_SETTINGS:
    case TAG_EMS_GET_POWER_SETTINGS: {
        const bool readback = response->tag == TAG_EMS_GET_POWER_SETTINGS;
        if (response->dataType != RSCP::eTypeContainer) return -1;
        Tags missing = {TAG_EMS_POWER_LIMITS_USED};
        if (g_ctx.ladeLeistungGesetzt) missing.insert(TAG_EMS_MAX_CHARGE_POWER);
        if (g_ctx.entladeLeistungGesetzt) missing.insert(TAG_EMS_MAX_DISCHARGE_POWER);
        auto settings = protocol->getValueAsContainer(response);
        bool valid = true;
        bool different = false;
        std::string confirmed;
        for (const auto& setting : settings) {
            const uint32_t field = setting.tag & ~ResponseBit;
            if (field != TAG_EMS_POWER_LIMITS_USED &&
                !(field == TAG_EMS_MAX_CHARGE_POWER && g_ctx.ladeLeistungGesetzt) &&
                !(field == TAG_EMS_MAX_DISCHARGE_POWER && g_ctx.entladeLeistungGesetzt)) continue;

            // EMS_RES_* kann einen Status pro Feld enthalten.
            // Bei Wertfeldern prüft SET nur den Typ. Maßgeblich ist GET.
            // validResponse hat die Feldlängen bereits geprüft.
            const bool resultTag = (setting.tag & ResponseBit) != 0;
            const bool byteStatus = setting.dataType == RSCP::eTypeChar8 ||
                                    setting.dataType == RSCP::eTypeUChar8;
            bool matches = false;
            if (!readback && (byteStatus || (resultTag && setting.dataType == RSCP::eTypeInt32))) {
                int code = byteStatus ? protocol->getValueAsChar8(&setting) : protocol->getValueAsInt32(&setting);
                // Das S10 liefert bei -d 0 auch Status 1. Erst das verzögerte
                // GET entscheidet, ob die angeforderte Grenze wirklich gilt.
                matches = code == 0 || (resultTag && code == 1);
                if (!matches) fprintf(stderr, "Leistungseinstellung 0x%08X: Status %d.\n", setting.tag, code);
            } else if (field == TAG_EMS_POWER_LIMITS_USED) {
                matches = setting.dataType == RSCP::eTypeBool;
                if (readback && matches) {
                    if (protocol->getValueAsBool(&setting) == g_ctx.automatischLeistungEinstellen)
                        different = true;
                    if (!g_ctx.automatischLeistungEinstellen) confirmed += "POWER_LIMITS_USED\n";
                }
            } else {
                matches = setting.dataType == RSCP::eTypeInt32 || setting.dataType == RSCP::eTypeUInt32;
                if (readback && matches) {
                    const bool charge = field == TAG_EMS_MAX_CHARGE_POWER;
                    const uint32_t watts = charge ? g_ctx.ladeLeistung : g_ctx.entladeLeistung;
                    if (protocol->getValueAsUInt32(&setting) != watts) different = true;
                    confirmed += charge ? "MAX_CHARGE_POWER " : "MAX_DISCHARGE_POWER ";
                    confirmed += std::to_string(watts) + " W\n";
                }
            }
            if (!missing.erase(field) || !matches) {
                fprintf(stderr, "Abweichende oder doppelte Quittung 0x%08X (Typ %u).\n",
                        setting.tag, unsigned(setting.dataType));
                valid = false;
            }
        }
        protocol->destroyValueData(settings);
        if (!valid || !missing.empty()) {
            for (const auto tag : missing) fprintf(stderr, "Fehlendes Leistungsfeld 0x%08X.\n", tag);
            fprintf(stderr, "Leistungseinstellung nicht bestätigt.\n");
            return -1;
        }
        if (different) return PowerPending;
        if (readback) fputs(confirmed.c_str(), stdout);
        break;
    }

    // History data responses
    case TAG_DB_HISTORY_DATA_DAY:
    case TAG_DB_HISTORY_DATA_WEEK:
    case TAG_DB_HISTORY_DATA_MONTH:
    case TAG_DB_HISTORY_DATA_YEAR: {
        if (!g_ctx.historieAbfrage) {
            printf("Unerwartete History-Response (Tag 0x%08X)\n", response->tag);
            break;
        }

        // Format start and end dates
        time_t startTime = g_ctx.historieStartTime;
        time_t endTime = g_ctx.historieStartTime + g_ctx.historieSpan - 1;

        char startStr[32] = "N/A", endStr[32] = "N/A";

        if (startTime >= 0) {
            struct tm startTm, endTm;

            // WICHTIG: localtime() überschreibt statischen Buffer!
            // Deshalb SOFORT nach jedem Aufruf kopieren!
            struct tm *pStartTm = localtime(&startTime);
            if (pStartTm) {
                startTm = *pStartTm;  // Sofort kopieren!
                strftime(startStr, sizeof(startStr), "%d.%m.%Y", &startTm);
            }

            struct tm *pEndTm = localtime(&endTime);
            if (pEndTm) {
                endTm = *pEndTm;  // Sofort kopieren!
                strftime(endStr, sizeof(endStr), "%d.%m.%Y", &endTm);
            }
        }

        if (!g_ctx.headerPrinted && g_ctx.rawOutput) {
            g_ctx.headerPrinted = true;
            printf("timestamp,pv_wh,bat_in_wh,bat_out_wh,grid_in_wh,grid_out_wh,consumption_wh\n");
        } else if (!g_ctx.rawOutput && !g_ctx.jsonOutput) {
            printf("Zeitraum: %s - %s\n", startStr, endStr);
        }

        std::vector<SRscpValue> historyData = protocol->getValueAsContainer(response);

        for(size_t i = 0; i < historyData.size(); ++i) {
            switch(historyData[i].tag) {
                case TAG_DB_SUM_CONTAINER: {
                    std::vector<SRscpValue> sumData = protocol->getValueAsContainer(&historyData[i]);

                    float batPowerIn = 0, batPowerOut = 0, dcPower = 0;
                    float gridPowerIn = 0, gridPowerOut = 0, consumption = 0;
                    float autarky = 0;

                    for(size_t j = 0; j < sumData.size(); ++j) {
                        switch(sumData[j].tag) {
                            case TAG_DB_GRAPH_INDEX:
                                DEBUG("DB_SUM graph index %u\n", protocol->getValueAsUInt32(&sumData[j]));
                                break;
                            case TAG_DB_BAT_POWER_IN:
                                batPowerIn = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_BAT_POWER_OUT:
                                batPowerOut = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_DC_POWER:
                                dcPower = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_GRID_POWER_IN:
                                gridPowerIn = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_GRID_POWER_OUT:
                                gridPowerOut = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_CONSUMPTION:
                                consumption = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_BAT_CHARGE_LEVEL:
                                DEBUG("DB_SUM SOC %.2f\n", protocol->getValueAsFloat32(&sumData[j]));
                                break;
                            case TAG_DB_AUTARKY:
                                autarky = protocol->getValueAsFloat32(&sumData[j]);
                                break;
                            case TAG_DB_BAT_CYCLE_COUNT:
                            case TAG_DB_CONSUMED_PRODUCTION:
                            case TAG_DB_PM_0_POWER:
                            case TAG_DB_PM_1_POWER:
                                // Diese Tags werden aktuell nicht ausgegeben
                                break;
                        }
                    }

                    if (g_ctx.jsonOutput) {
                        json::Object summary;
                        const char* type = nullptr;
                        const char* interval = nullptr;
                        switch (response->tag) {
                            case TAG_DB_HISTORY_DATA_DAY: type = "Tag"; interval = "15 Minuten"; break;
                            case TAG_DB_HISTORY_DATA_WEEK: type = "Woche"; interval = "1 Stunde"; break;
                            case TAG_DB_HISTORY_DATA_MONTH: type = "Monat"; interval = "1 Tag"; break;
                            default: type = "Jahr"; interval = "1 Woche"; break;
                        }
                        summary.text("type", type);
                        summary.text("start_date", startStr);
                        summary.text("end_date", endStr);
                        summary.text("interval", interval);
                        summary.add("pv_production_kwh", json::decimal(dcPower / 1000.0));
                        summary.add("battery_charge_kwh", json::decimal(batPowerIn / 1000.0));
                        summary.add("battery_discharge_kwh", json::decimal(batPowerOut / 1000.0));
                        summary.add("grid_import_kwh", json::decimal(gridPowerOut / 1000.0));
                        summary.add("grid_export_kwh", json::decimal(gridPowerIn / 1000.0));
                        summary.add("consumption_kwh", json::decimal(consumption / 1000.0));
                        if (autarky > 0) summary.add("autarky_percent", json::decimal(autarky));
                        output.result = summary.str();
                    } else if (!g_ctx.rawOutput) {
                        printf("PV-Produktion:      %.2f kWh\n", dcPower / 1000.0);
                        printf("Batterie geladen:   %.2f kWh\n", batPowerIn / 1000.0);
                        printf("Batterie entladen:  %.2f kWh\n", batPowerOut / 1000.0);
                        printf("Netzbezug:          %.2f kWh\n", gridPowerOut / 1000.0);
                        printf("Netzeinspeisung:    %.2f kWh\n", gridPowerIn / 1000.0);
                        printf("Hausverbrauch:      %.2f kWh\n", consumption / 1000.0);
                        if (autarky > 0) printf("Autarkie:           %.1f %%\n", autarky);
                    }

                    protocol->destroyValueData(sumData);
                    break;
                }
                case TAG_DB_VALUE_CONTAINER: {
                    if (g_ctx.rawOutput) {
                        std::vector<SRscpValue> valData = protocol->getValueAsContainer(&historyData[i]);

                        float vBatIn = 0, vBatOut = 0, vDC = 0;
                        float vGridIn = 0, vGridOut = 0, vConsumption = 0;

                        for(size_t j = 0; j < valData.size(); ++j) {
                            switch(valData[j].tag) {
                                case TAG_DB_GRAPH_INDEX:
                                    DEBUG("DB_VALUE graph index %u\n", protocol->getValueAsUInt32(&valData[j]));
                                    break;
                                case TAG_DB_BAT_POWER_IN:
                                    vBatIn = protocol->getValueAsFloat32(&valData[j]);
                                    break;
                                case TAG_DB_BAT_POWER_OUT:
                                    vBatOut = protocol->getValueAsFloat32(&valData[j]);
                                    break;
                                case TAG_DB_DC_POWER:
                                    vDC = protocol->getValueAsFloat32(&valData[j]);
                                    break;
                                case TAG_DB_GRID_POWER_IN:
                                    vGridIn = protocol->getValueAsFloat32(&valData[j]);
                                    break;
                                case TAG_DB_GRID_POWER_OUT:
                                    vGridOut = protocol->getValueAsFloat32(&valData[j]);
                                    break;
                                case TAG_DB_CONSUMPTION:
                                    vConsumption = protocol->getValueAsFloat32(&valData[j]);
                                    break;
                            }
                        }

                        // A day contains an initial point and one endpoint per interval.
                        uint64_t elapsed = g_ctx.rawCounter * g_ctx.historieInterval;
                        if (elapsed > g_ctx.historieSpan) {
                            protocol->destroyValueData(valData);
                            protocol->destroyValueData(historyData);
                            fprintf(stderr, "Weitere Messwerte außerhalb des angeforderten Zeitraums.\n");
                            return -1;
                        }
                        time_t valTime = g_ctx.historieStartTime + elapsed;
                        char valTimeStr[32] = "N/A";
                        if (g_ctx.unixTimestamp) {
                            snprintf(valTimeStr, sizeof(valTimeStr), "%lld", (long long)valTime);
                        } else {
                            struct tm local = {};
                            if (localtime_r(&valTime, &local))
                                strftime(valTimeStr, sizeof(valTimeStr), "%Y-%m-%d %H:%M", &local);
                        }

                        // CSV: timestamp,pv_wh,bat_in_wh,bat_out_wh,grid_in_wh,grid_out_wh,consumption_wh
                        printf("%s,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f\n",
                            valTimeStr, vDC, vBatIn, vBatOut, vGridIn, vGridOut, vConsumption);
                        g_ctx.rawCounter++;

                        protocol->destroyValueData(valData);

                    }
                    break;
                }
                default:
                    fprintf(stderr, "  Unbekannter History-Sub-Tag 0x%08X\n", historyData[i].tag);
                    break;
            }
        }

        protocol->destroyValueData(historyData);
        break;
    }

    // ...
    default:
        // Generic handler for read requests
        if (g_ctx.werteAbfragen) {
            if (!g_ctx.quietMode) {
                printf("Tag 0x%08X: ", response->tag);
            }
            switch(response->dataType) {
                case RSCP::eTypeBool: {
                    bool bValue = protocol->getValueAsBool(response);
                    printFormattedValue(response->tag, bValue ? "true" : "false", bValue ? 1 : 0);
                    break;
                }
                case RSCP::eTypeChar8: {
                    int8_t value = protocol->getValueAsChar8(response);
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%d", value);
                    printFormattedValue(response->tag, buf, value);
                    break;
                }
                case RSCP::eTypeUChar8: {
                    uint8_t value = protocol->getValueAsUChar8(response);
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%u", value);
                    printFormattedValue(response->tag, buf, value);
                    break;
                }
                case RSCP::eTypeInt16: {
                    int16_t value = protocol->getValueAsInt16(response);
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%d", value);
                    printFormattedValue(response->tag, buf, value);
                    break;
                }
                case RSCP::eTypeUInt16: {
                    uint16_t value = protocol->getValueAsUInt16(response);
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%u", value);
                    printFormattedValue(response->tag, buf, value);
                    break;
                }
                case RSCP::eTypeInt32: {
                    int32_t value = protocol->getValueAsInt32(response);
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%d", value);
                    printFormattedValue(response->tag, buf, value);
                    break;
                }
                case RSCP::eTypeUInt32: {
                    uint32_t value = protocol->getValueAsUInt32(response);
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%u", value);
                    printFormattedValue(response->tag, buf, value);
                    break;
                }
                case RSCP::eTypeInt64: {
                    long long value = (long long)protocol->getValueAsInt64(response);
                    // Check if value looks like a millisecond timestamp (between 2020-2040)
                    if (!g_ctx.quietMode && value > 1577836800000LL && value < 2209075200000LL) {
                        time_t seconds = (time_t)(value / 1000);
                        int milliseconds = value % 1000;
                        struct tm timeinfo = {};
                        char timeStr[80];
                        if (!localtime_r(&seconds, &timeinfo) ||
                            !strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &timeinfo)) {
                            fprintf(stderr, "Lokale Zeit unbekannt.\n");
                            return -1;
                        }
                        printf("%s.%03d\n", timeStr, milliseconds);
                    } else {
                        printf("%lld\n", value);
                    }
                    break;
                }
                case RSCP::eTypeUInt64: {
                    unsigned long long value = (unsigned long long)protocol->getValueAsUInt64(response);
                    // Check if value looks like a millisecond timestamp (between 2020-2040)
                    if (!g_ctx.quietMode && value > 1577836800000ULL && value < 2209075200000ULL) {
                        time_t seconds = (time_t)(value / 1000);
                        int milliseconds = value % 1000;
                        struct tm timeinfo = {};
                        char timeStr[80];
                        if (!localtime_r(&seconds, &timeinfo) ||
                            !strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &timeinfo)) {
                            fprintf(stderr, "Lokale Zeit unbekannt.\n");
                            return -1;
                        }
                        printf("%s.%03d\n", timeStr, milliseconds);
                    } else {
                        printf("%llu\n", value);
                    }
                    break;
                }
                case RSCP::eTypeFloat32: {
                    float value = protocol->getValueAsFloat32(response);
                    char buf[64];
                    snprintf(buf, sizeof(buf), "%.2f", value);
                    if (std::fabs(value) < std::ldexp(1.0, 63))
                        printFormattedValue(response->tag, buf, int64_t(value));
                    else
                        printf("%s\n", buf);
                    break;
                }
                case RSCP::eTypeDouble64:
                    printf("%.2f\n", protocol->getValueAsDouble64(response));
                    break;
                case RSCP::eTypeBitfield:
                    printf("%s\n", json::bitfield(*response).c_str());
                    break;
                case RSCP::eTypeString: {
                    std::string str = protocol->getValueAsString(response);
                    printf("%s\n", str.c_str());
                    break;
                }
                case RSCP::eTypeContainer: {
                    std::vector<SRscpValue> container = protocol->getValueAsContainer(response);
                    if (!g_ctx.quietMode) {
                        printf("Container (%zu Elemente)\n", container.size());
                        for(size_t i = 0; i < container.size(); ++i) {
                            printf("  [%zu] ", i);
                            handleResponseValue(protocol, &container[i]);
                        }
                    } else {
                        for(size_t i = 0; i < container.size(); ++i) {
                            handleResponseValue(protocol, &container[i]);
                        }
                    }
                    protocol->destroyValueData(container);
                    break;
                }
                case RSCP::eTypeByteArray: {
                    if (!g_ctx.quietMode) {
                        printf("ByteArray (Laenge: %d bytes): ", response->length);
                    }
                    int displayLength = response->length > 16 ? 16 : response->length;
                    for(int i = 0; i < displayLength; i++) {
                        printf("%02X ", response->data[i]);
                    }
                    if(response->length > 16) {
                        printf("... ");
                    }
                    printf("\n");
                    break;
                }
                case RSCP::eTypeTimestamp: {
                    SRscpTimestamp ts = protocol->getValueAsTimestamp(response);
                    if (!g_ctx.quietMode) {
                        // Validate timestamp is in reasonable range (2000-2100)
                        if (ts.seconds > 946684800ULL && ts.seconds < 4102444800ULL) {
                            time_t seconds = (time_t)ts.seconds;
                            struct tm timeinfo;
                            localtime_r(&seconds, &timeinfo);
                            char timeStr[80];
                            strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &timeinfo);
                            printf("%s.%03u\n", timeStr, ts.nanoseconds / 1000000);
                        } else {
                            printf("%lld.%09u (ungültiger Timestamp)\n", (long long)ts.seconds, ts.nanoseconds);
                        }
                    } else {
                        printf("%llu.%09u\n", (unsigned long long)ts.seconds, ts.nanoseconds);
                    }
                    break;
                }
                default:
                    if (!g_ctx.quietMode) {
                        printf("Unbekannter Datentyp %d\n", response->dataType);
                    }
                    break;
            }
        } else {
            printf("Unknown tag %08X\n", response->tag);
        }
        break;
    }
    return 0;
}

// Register each acknowledgement, including combined -c/-d/-e requests.
static int processReceiveBuffer(const uint8_t* bytes, int length, const Tags& expected, Tags& pending, bool& powerPending) {
    RscpProtocol protocol;
    SRscpFrame frame = {};
    int size = protocol.parseFrame(bytes, length, &frame);
    if (size == RSCP::ERR_INVALID_FRAME_LENGTH) return 0;
    if (size < 0) return size;
    for (const auto& value : frame.data) {
        if (!validResponse(protocol, value)) {
            protocol.destroyFrameData(frame);
            return RSCP::ERR_INVALID_INPUT;
        }
    }
    for (auto& value : frame.data) {
        uint32_t tag = value.tag;
        if (g_ctx.modulInfoDump && g_ctx.needMoreDCBRequests && tag == TAG_BAT_DCB_INFO)
            tag = TAG_BAT_DATA;
        if (g_ctx.setEPReserve && tag == TAG_EP_EP_RESERVE) tag = TAG_EP_SET_EP_RESERVE;
        if (!expected.count(tag)) continue;
        if (value.dataType == RSCP::eTypeNone ||
            (g_ctx.historieAbfrage && tag != TAG_RSCP_AUTHENTICATION && value.dataType != RSCP::eTypeContainer)) {
            protocol.destroyFrameData(frame);
            return RSCP::ERR_INVALID_INPUT;
        }
        int result = g_ctx.werteAbfragen && tag != TAG_RSCP_AUTHENTICATION
            ? query::unpack(protocol, value, g_ctx, handleResponseValue)
            : handleResponseValue(&protocol, &value);
        if (result < 0) {
            protocol.destroyFrameData(frame);
            return RSCP::ERR_INVALID_INPUT;
        }
        if (result == PowerPending) powerPending = true;
        pending.erase(tag);
    }
    protocol.destroyFrameData(frame);
    return size;
}

static bool receiveLoop(const Tags& expected, bool& powerPending) {
    Tags pending = expected;
    std::vector<uint8_t> buffer(ROUNDUP(RSCP_MAX_FRAME_LENGTH, AES_BLOCK_SIZE));
    size_t used = 0;
    unsigned frames = 0;
    while (!pending.empty() || used) {
        if (used == buffer.size()) {
            fprintf(stderr, "RSCP-Frame zu groß.\n");
            return false;
        }
        int count = SocketRecvData(iSocket, buffer.data() + used, buffer.size() - used);
        if (count <= 0) {
            if (!count) fprintf(stderr, "Verbindung geschlossen.\n");
            else if (errno == EAGAIN || errno == EWOULDBLOCK)
                fprintf(stderr, "Zeitüberschreitung beim Empfang. Bestätigung fehlt.\n");
            else perror("Empfang");
            return false;
        }
        used += count;
        while (used >= AES_BLOCK_SIZE) {
            size_t length = ROUNDDOWN(used, AES_BLOCK_SIZE);
            std::vector<uint8_t> plain(length);
            aesDecrypter.SetIV(ucDecryptionIV, AES_BLOCK_SIZE);
            aesDecrypter.Decrypt(buffer.data(), plain.data(), length / AES_BLOCK_SIZE);
            int size = processReceiveBuffer(plain.data(), length, expected, pending, powerPending);
            if (size < 0) {
                fprintf(stderr, "RSCP-Antwort fehlgeschlagen (%d).\n", size);
                return false;
            }
            if (!size) break;
            if (++frames > 256) {
                fprintf(stderr, "Zu viele Antwort-Frames.\n");
                return false;
            }
            size_t consumed = ROUNDUP(size, AES_BLOCK_SIZE);
            memcpy(ucDecryptionIV, buffer.data() + consumed - AES_BLOCK_SIZE, AES_BLOCK_SIZE);
            used -= consumed;
            memmove(buffer.data(), buffer.data() + consumed, used);
        }
    }
    return true;
}

static bool mainLoop() {
    RscpProtocol protocol;
    unsigned powerReads = 0;
    for (;;) {
        const bool login = !iAuthenticated;
        const bool fetchingBlock = g_ctx.needMoreDCBRequests;
        Tags expected;
        SRscpFrameBuffer frame = {};
        if (createRequest(&frame, expected, powerReads != 0) < 0 || !frame.dataLength || expected.empty()) {
            protocol.destroyFrameData(frame);
            fprintf(stderr, "RSCP-Anfrage konnte nicht erstellt werden.\n");
            return false;
        }
        std::vector<uint8_t> bytes(ROUNDUP(frame.dataLength, AES_BLOCK_SIZE));
        memcpy(bytes.data(), frame.data, frame.dataLength);
        protocol.destroyFrameData(frame);
        aesEncrypter.SetIV(ucEncryptionIV, AES_BLOCK_SIZE);
        aesEncrypter.Encrypt(bytes.data(), bytes.data(), bytes.size() / AES_BLOCK_SIZE);
        memcpy(ucEncryptionIV, bytes.data() + bytes.size() - AES_BLOCK_SIZE, AES_BLOCK_SIZE);
        if (SocketSendData(iSocket, bytes.data(), bytes.size()) != int(bytes.size())) {
            fprintf(stderr, "RSCP-Sendefehler.\n");
            return false;
        }
        bool powerPending = false;
        if (!receiveLoop(expected, powerPending)) return false;
        if (login) {
            if (!iAuthenticated) return false;
            continue;
        }
        if (expected.count(TAG_EMS_SET_POWER_SETTINGS)) {
            // Der SET-Container kann noch die alten Werte enthalten. Erst nach
            // der Übernahme lesen, ohne den kombinierten Auftrag zu wiederholen.
            powerReads = 1;
            sleep(2);
            continue;
        }
        if (powerPending) {
            if (!powerReads || powerReads >= 3) {
                fprintf(stderr, "Leistungseinstellung nicht bestätigt. Abweichung beim Rücklesen.\n");
                return false;
            }
            ++powerReads;
            sleep(1);
            continue;
        }
        // Only a confirmed DCB advances the index. Never resend a control command.
        if (fetchingBlock) ++g_ctx.currentDCBIndex;
        if (g_ctx.needMoreDCBRequests && g_ctx.currentDCBIndex < g_ctx.totalDCBs) continue;
        if (g_ctx.jsonOutput) {
            if (g_ctx.modulInfoDump) output.result = output.module(g_ctx.batIndex);
            if (g_ctx.systemInfo) output.result = output.info.str();
            if (output.result.empty()) {
                fprintf(stderr, "Keine vollständige JSON-Antwort erhalten.\n");
                return false;
            }
            puts(output.result.c_str());
        }
        if (!g_ctx.watch) return true;
        // parseArguments/checkArguments restrict repeated requests to single-tag reads.
        fflush(stdout);
        sleep(g_ctx.watchInterval);
        output = json::Output();
    }
}

void connectToServer(void){

    DEBUG("Connecting to server %s:%u\n", e3dc_config.server_ip, e3dc_config.server_port);

    iSocket = SocketConnect(e3dc_config.server_ip, e3dc_config.server_port);

    if(iSocket < 0) {
        fprintf(stderr, "Connection failed\n");
        exit(EXIT_FAILURE);
    }
    DEBUG("Connected successfully\n");

    // create AES key and set AES parameters
    {
        // initialize AES encryptor and decryptor IV
        memset(ucDecryptionIV, 0xff, AES_BLOCK_SIZE);
        memset(ucEncryptionIV, 0xff, AES_BLOCK_SIZE);

        // limit password length to AES_KEY_SIZE
        int64_t iPasswordLength = strlen(e3dc_config.aes_password);
        if(iPasswordLength > AES_KEY_SIZE)
                iPasswordLength = AES_KEY_SIZE;

        // copy up to 32 bytes of AES key password
        uint8_t ucAesKey[AES_KEY_SIZE];
        memset(ucAesKey, 0xff, AES_KEY_SIZE);
        memcpy(ucAesKey, e3dc_config.aes_password, iPasswordLength);

        // set encryptor and decryptor parameters
        aesDecrypter.SetParameters(AES_KEY_SIZE * 8, AES_BLOCK_SIZE * 8);
        aesEncrypter.SetParameters(AES_KEY_SIZE * 8, AES_BLOCK_SIZE * 8);
        aesDecrypter.StartDecryption(ucAesKey);
        aesEncrypter.StartEncryption(ucAesKey);
    }

}

int main(int argc, char *argv[])
{

    parseArguments(argc, argv, g_ctx);
    // A module dump in JSON has a fixed schema. Never derive field names from labels.
    if (g_ctx.checkTags || g_ctx.listTags || g_ctx.werteAbfragen ||
        (g_ctx.modulInfoDump ? !g_ctx.jsonOutput : g_ctx.explicitTags)) {
        if (!tagFile.load(g_ctx.tagfilePath, g_ctx.checkTags)) return EXIT_FAILURE;
    }
    if (g_ctx.checkTags) return EXIT_SUCCESS;

    // Handle -l option early (no device connection needed)
    if (g_ctx.listTags) {
        if (g_ctx.werteAbfragen || g_ctx.modulInfoDump || g_ctx.leistungAendern || g_ctx.setEPReserve ||
            g_ctx.manuelleSpeicherladung || g_ctx.historieAbfrage || g_ctx.rawOutput || g_ctx.quietMode ||
            g_ctx.historieDatum || g_ctx.systemInfo || g_ctx.watch || g_ctx.jsonOutput) invalid("-l kann nicht mit anderen Befehlen kombiniert werden");
        tagFile.list(g_ctx.listCategory);
        return 0;
    }

    // Konvertiere Tag-Namen zu Hex-Wert (nach loadTagsFile)
    if (g_ctx.werteAbfragen && g_ctx.tagName != NULL) {
        g_ctx.leseTag = tagFile.resolve(g_ctx.tagName);
    }
    if (g_ctx.werteAbfragen) query::validate(g_ctx);

    // Lese Konfigurationsdatei
    readConfig(g_ctx, e3dc_config, debug);

    // Argumente der Kommandozeile plausibilisieren
    checkArguments(g_ctx, e3dc_config);

    // Verbinde mit Hauskraftwerk
    connectToServer();

    // Starte Sende- / Empfangsschleife
    bool success = mainLoop();

    // Trenne Verbindung zum Hauskraftwerk
    SocketClose(iSocket);

    DEBUG("Ende!\n\n");

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
