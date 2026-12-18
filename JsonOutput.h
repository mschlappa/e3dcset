#pragma once

#include <map>
#include <string>
#include <vector>
#include "RscpProtocol.h"

// Hold formatted fields until every expected response has been validated.
// In particular, never pass half a JSON object to the EnergyLink history API.
namespace json {
std::string moduleKey(uint32_t response);
std::string quote(const std::string& text);
std::string decimal(double value, int precision = 2);
std::string bitfield(const SRscpValue& value, size_t minBytes = 4);
std::string scalar(RscpProtocol& protocol, const SRscpValue& value);
std::string reading(RscpProtocol& protocol, const SRscpValue& value, const char* description);

class Object {
    std::string fields;
public:
    void add(const std::string& name, const std::string& encoded);
    void text(const std::string& name, const std::string& value) { add(name, quote(value)); }
    std::string str() const { return "{" + fields + "}"; }
};

struct Output {
    Object info;
    Object battery;
    std::map<int, Object> blocks;
    std::string result;
    std::string module(uint16_t index) const;
};
}
