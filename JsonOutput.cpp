#include "JsonOutput.h"
#include "RscpTags.h"
#include <cstdio>

namespace json {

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

std::string scalar(RscpProtocol& p, const SRscpValue& v) {
    switch (v.dataType) {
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
        case RSCP::eTypeBitfield: {
            char buf[16];
            snprintf(buf, sizeof(buf), "0x%08X", p.getValueAsUInt32(&v));
            return quote(buf);
        }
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
