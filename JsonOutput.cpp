#include "JsonOutput.h"
#include "RscpTags.h"
#include "TagFile.h"
#include <cstdio>

namespace json {

// Preserve the original wire-to-JSON mapping independently of editable aliases.
// This describes output only. It never limits or initiates a request.
std::string moduleKey(uint32_t response) {
    switch (response) {
#define MODULE_FIELD(name) case (TAG_##name | ResponseBit): return #name;
        MODULE_FIELD(BAT_REQ_RSOC)
        MODULE_FIELD(BAT_REQ_ASOC)
        MODULE_FIELD(BAT_REQ_MODULE_VOLTAGE)
        MODULE_FIELD(BAT_REQ_CURRENT)
        MODULE_FIELD(BAT_REQ_MAX_BAT_VOLTAGE)
        MODULE_FIELD(BAT_REQ_MAX_CHARGE_CURRENT)
        MODULE_FIELD(BAT_REQ_MAX_DISCHARGE_CURRENT)
        MODULE_FIELD(BAT_REQ_CHARGE_CYCLES)
        MODULE_FIELD(BAT_REQ_TERMINAL_VOLTAGE)
        MODULE_FIELD(BAT_REQ_STATUS_CODE)
        MODULE_FIELD(BAT_REQ_ERROR_CODE)
        MODULE_FIELD(BAT_REQ_DEVICE_NAME)
        MODULE_FIELD(BAT_REQ_DCB_COUNT)
        MODULE_FIELD(BAT_REQ_INFO)
        MODULE_FIELD(BAT_REQ_DEVICE_STATE)
        MODULE_FIELD(BAT_DCB_INDEX)
        MODULE_FIELD(BAT_DCB_LAST_MESSAGE_TIMESTAMP)
        MODULE_FIELD(BAT_DCB_MAX_CHARGE_VOLTAGE)
        MODULE_FIELD(BAT_DCB_MAX_CHARGE_CURRENT)
        MODULE_FIELD(BAT_DCB_END_OF_DISCHARGE)
        MODULE_FIELD(BAT_DCB_MAX_DISCHARGE_CURRENT)
        MODULE_FIELD(BAT_DCB_FULL_CHARGE_CAPACITY)
        MODULE_FIELD(BAT_DCB_REMAINING_CAPACITY)
        MODULE_FIELD(BAT_DCB_SOC)
        MODULE_FIELD(BAT_DCB_SOH)
        MODULE_FIELD(BAT_DCB_CYCLE_COUNT)
        MODULE_FIELD(BAT_DCB_CURRENT)
        MODULE_FIELD(BAT_DCB_VOLTAGE)
        MODULE_FIELD(BAT_DCB_CURRENT_AVG_30S)
        MODULE_FIELD(BAT_DCB_VOLTAGE_AVG_30S)
        MODULE_FIELD(BAT_DCB_DESIGN_CAPACITY)
        MODULE_FIELD(BAT_DCB_DESIGN_VOLTAGE)
        MODULE_FIELD(BAT_DCB_CHARGE_LOW_TEMPERATURE)
        MODULE_FIELD(BAT_DCB_CHARGE_HIGH_TEMPERATURE)
        MODULE_FIELD(BAT_DCB_MANUFACTURE_DATE)
        MODULE_FIELD(BAT_DCB_SERIALNO)
        MODULE_FIELD(BAT_DCB_PROTOCOL_VERSION)
        MODULE_FIELD(BAT_DCB_FW_VERSION)
        MODULE_FIELD(BAT_DCB_DATA_TABLE_VERSION)
        MODULE_FIELD(BAT_DCB_PCB_VERSION)
        MODULE_FIELD(BAT_DCB_NR_SERIES_CELL)
        MODULE_FIELD(BAT_DCB_NR_PARALLEL_CELL)
        MODULE_FIELD(BAT_DCB_MANUFACTURE_NAME)
        MODULE_FIELD(BAT_DCB_DEVICE_NAME)
        MODULE_FIELD(BAT_DCB_SERIALCODE)
        MODULE_FIELD(BAT_DCB_NR_SENSOR)
        MODULE_FIELD(BAT_DCB_STATUS)
        MODULE_FIELD(BAT_DCB_WARNING)
        MODULE_FIELD(BAT_DCB_ALARM)
        MODULE_FIELD(BAT_DCB_ERROR)
#undef MODULE_FIELD
        default:
            char hex[16];
            snprintf(hex, sizeof(hex), "0x%08X", response);
            return hex;
    }
}

std::string quote(const std::string& text) {
    std::string s = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            s += '\\';
            s += c;
        } else if (c < 0x20) {
            char escaped[7];
            snprintf(escaped, sizeof(escaped), "\\u%04x", unsigned(c));
            s += escaped;
        } else {
            s += c;
        }
    }
    return s + '"';
}

std::string decimal(double value, int precision) {
    // All incoming floats have already been checked for finiteness.
    char buf[336];
    snprintf(buf, sizeof(buf), "%.*f", precision, value);
    return buf;
}

void Object::add(const std::string& name, const std::string& encoded) {
    if (!fields.empty()) fields += ',';
    fields += quote(name) + ":" + encoded;
}

static const char* typeName(uint8_t type) {
    switch (type) {
        case RSCP::eTypeContainer: return "container";
        case RSCP::eTypeBool: return "bool";
        case RSCP::eTypeChar8: return "char8";
        case RSCP::eTypeUChar8: return "uchar8";
        case RSCP::eTypeInt16: return "int16";
        case RSCP::eTypeUInt16: return "uint16";
        case RSCP::eTypeInt32: return "int32";
        case RSCP::eTypeUInt32: return "uint32";
        case RSCP::eTypeInt64: return "int64";
        case RSCP::eTypeUInt64: return "uint64";
        case RSCP::eTypeFloat32: return "float32";
        case RSCP::eTypeDouble64: return "double64";
        case RSCP::eTypeString: return "string";
        case RSCP::eTypeTimestamp: return "timestamp";
        case RSCP::eTypeByteArray: return "bytes";
        case RSCP::eTypeBitfield: return "bitfield";
        default: return "unknown";
    }
}

std::string bitfield(const SRscpValue& v, size_t minBytes) {
    // Preserve the existing little-endian numeric display, including wide fields.
    std::string text = "0x";
    if (v.length < minBytes) text.append((minBytes - v.length) * 2, '0');
    for (size_t i = v.length; i > 0; --i) {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02X", v.data[i - 1]);
        text += hex;
    }
    return text;
}

std::string scalar(RscpProtocol& p, const SRscpValue& v) {
    switch (v.dataType) {
        case RSCP::eTypeContainer: {
            // Ordered entries preserve repeated fields, e.g. individual cells.
            auto children = p.getValueAsContainer(&v);
            std::string items;
            for (const auto& child : children) {
                if (!items.empty()) items += ',';
                items += reading(p, child, nullptr);
            }
            p.destroyValueData(children);
            return "[" + items + "]";
        }
        case RSCP::eTypeBool: return p.getValueAsBool(&v) ? "true" : "false";
        case RSCP::eTypeChar8: return std::to_string(p.getValueAsChar8(&v));
        case RSCP::eTypeUChar8: return std::to_string(p.getValueAsUChar8(&v));
        case RSCP::eTypeInt16: return std::to_string(p.getValueAsInt16(&v));
        case RSCP::eTypeUInt16: return std::to_string(p.getValueAsUInt16(&v));
        case RSCP::eTypeInt32: return std::to_string(p.getValueAsInt32(&v));
        case RSCP::eTypeUInt32: return std::to_string(p.getValueAsUInt32(&v));
        case RSCP::eTypeInt64: return std::to_string(p.getValueAsInt64(&v));
        case RSCP::eTypeUInt64: return std::to_string(p.getValueAsUInt64(&v));
        case RSCP::eTypeFloat32: return decimal(p.getValueAsFloat32(&v));
        case RSCP::eTypeDouble64: return decimal(p.getValueAsDouble64(&v));
        case RSCP::eTypeString: return quote(p.getValueAsString(&v));
        case RSCP::eTypeTimestamp: {
            auto ts = p.getValueAsTimestamp(&v);
            char buf[48];
            snprintf(buf, sizeof(buf), "%llu.%09u", (unsigned long long)ts.seconds, ts.nanoseconds);
            return buf;
        }
        case RSCP::eTypeBitfield: return quote(bitfield(v));
        case RSCP::eTypeByteArray: {
            std::string bytes;
            for (size_t i = 0; i < v.length; ++i) {
                char hex[3];
                snprintf(hex, sizeof(hex), "%02X", v.data[i]);
                bytes += hex;
            }
            return quote(bytes);
        }
        default: return "null";
    }
}

std::string reading(RscpProtocol& p, const SRscpValue& value, const char* description) {
    Object o;
    o.add("tag", std::to_string(value.tag));
    if (value.dataType == RSCP::eTypeError) {
        o.text("type", "error");
        o.add("code", std::to_string(p.getValueAsUInt32(&value)));
        o.add("value", "null");
        return o.str();
    }
    const char* power = nullptr;
    switch (value.tag) {
        case TAG_EMS_POWER_PV: power = "EMS_POWER_PV"; break;
        case TAG_EMS_POWER_BAT: power = "EMS_POWER_BAT"; break;
        case TAG_EMS_POWER_GRID: power = "EMS_POWER_GRID"; break;
        case TAG_EMS_POWER_HOME: power = "EMS_POWER_HOME"; break;
        case TAG_EMS_POWER_ADD: power = "EMS_POWER_ADD"; break;
    }
    if (power) {
        o.text("name", power);
        o.add("value", scalar(p, value));
        o.text("unit", "W");
    } else {
        if (description && *description) o.text("description", description);
        o.text("type", typeName(value.dataType));
        // Preserve millivolt differences in repeated cell readings.
        if (value.tag == TAG_BAT_DCB_CELL_VOLTAGE && value.dataType == RSCP::eTypeFloat32)
            o.add("value", decimal(p.getValueAsFloat32(&value), 3));
        else
            o.add("value", scalar(p, value));
    }
    return o.str();
}

std::string Output::module(uint16_t index) const {
    Object data = battery;
    std::string array;
    for (const auto& entry : blocks) {
        if (!array.empty()) array += ',';
        array += entry.second.str();
    }
    data.add("dcbs", "[" + array + "]");
    Object obj;
    obj.add("module", std::to_string(index));
    obj.add("data", data.str());
    return obj.str();
}
}
