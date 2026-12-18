#include "ReadQuery.h"
#include "TagFile.h"
#include "RscpTags.h"

namespace query {
namespace {
struct Device {
    uint32_t data, index;
};

Device device(uint32_t tag) {
    switch (tag >> 24) {
        case 0x02: return {TAG_PVI_REQ_DATA, TAG_PVI_INDEX};
        case 0x03: return {TAG_BAT_REQ_DATA, TAG_BAT_INDEX};
        case 0x04: return {TAG_DCDC_REQ_DATA, TAG_DCDC_INDEX};
        case 0x05: return {TAG_PM_REQ_DATA, TAG_PM_INDEX};
        case 0x0e: return {TAG_WB_REQ_DATA, TAG_WB_INDEX};
        default: return {0, 0};
    }
}

bool indexedPvi(uint32_t id) {
    switch (id) {
        case TAG_PVI_REQ_TEMPERATURE:
        case TAG_PVI_REQ_AC_POWER: case TAG_PVI_REQ_AC_VOLTAGE: case TAG_PVI_REQ_AC_CURRENT:
        case TAG_PVI_REQ_DC_POWER: case TAG_PVI_REQ_DC_VOLTAGE: case TAG_PVI_REQ_DC_CURRENT:
            return true;
        default: return false;
    }
}

bool cells(uint32_t id) {
    return id == TAG_BAT_REQ_DCB_ALL_CELL_TEMPERATURES || id == TAG_BAT_REQ_DCB_ALL_CELL_VOLTAGES;
}

// Called after validResponse has checked the wire lengths.
bool matches(RscpProtocol& p, const SRscpValue& v, uint16_t index) {
    switch (v.dataType) {
        case RSCP::eTypeUChar8: return p.getValueAsUChar8(&v) == index;
        case RSCP::eTypeUInt16: return p.getValueAsUInt16(&v) == index;
        case RSCP::eTypeUInt32: return p.getValueAsUInt32(&v) == index;
        case RSCP::eTypeInt32: return p.getValueAsInt32(&v) == index;
        default: return false;
    }
}

SRscpValue* select(RscpProtocol& p, std::vector<SRscpValue>& fields,
                   uint32_t indexTag, uint16_t index, uint32_t valueTag) {
    if (!hasIndex(p, fields, indexTag, index)) return nullptr;
    SRscpValue* result = nullptr;
    for (auto& field : fields) {
        if (field.tag != valueTag) continue;
        if (result || field.dataType == RSCP::eTypeNone) return nullptr;
        result = &field;
    }
    return result;
}

// Accept one list of repeated cell values, optionally wrapped in BAT_DATA.
// Verify any supplied block index before passing the complete list to the output.
int unpackCells(RscpProtocol& p, SRscpValue& v, const CommandContext& ctx, Handler handle) {
    if (v.dataType != RSCP::eTypeContainer) return -1;
    auto fields = p.getValueAsContainer(&v);
    SRscpValue* wrapper = nullptr;
    bool valid = true, indexed = false;
    for (auto& f : fields) {
        if (f.tag == TAG_BAT_DCB_INDEX || f.tag == TAG_BAT_INDEX) {
            if (indexed || !matches(p, f, ctx.channel)) valid = false;
            indexed = true;
        } else if (f.tag == TAG_BAT_DATA) {
            if (wrapper || f.dataType != RSCP::eTypeContainer) valid = false;
            wrapper = &f;
        }
    }
    if (wrapper && fields.size() != (indexed ? 2u : 1u)) valid = false;
    auto nested = valid && wrapper ? p.getValueAsContainer(wrapper) : std::vector<SRscpValue>{};
    const uint32_t item = ctx.leseTag == TAG_BAT_REQ_DCB_ALL_CELL_TEMPERATURES
        ? TAG_BAT_DCB_CELL_TEMPERATURE : TAG_BAT_DCB_CELL_VOLTAGE;
    size_t count = 0;
    for (const auto& cell : (wrapper ? nested : fields)) {
        if (!wrapper && (cell.tag == TAG_BAT_DCB_INDEX || cell.tag == TAG_BAT_INDEX)) continue;
        if (cell.tag != item || cell.dataType != RSCP::eTypeFloat32) valid = false;
        ++count;
    }
    int result = -1;
    if (valid && count) {
        // Remove the optional index so the JSON array contains only measurements.
        SRscpValue list = {};
        // The wire struct is packed. Bind the protocol reference to an aligned copy.
        const SRscpTag id = v.tag;
        p.createContainerValue(&list, id);
        for (const auto& cell : (wrapper ? nested : fields))
            if (cell.tag == item && p.appendValue(&list, cell) != RSCP::OK) valid = false;
        if (valid) result = handle(&p, &list);
        p.destroyValueData(list);
    }
    p.destroyValueData(nested);
    p.destroyValueData(fields);
    return result;
}
}

bool hasIndex(RscpProtocol& p, const std::vector<SRscpValue>& fields, uint32_t tag, uint16_t index) {
    bool found = false;
    for (const auto& f : fields) {
        if (f.tag != tag) continue;
        if (found || !matches(p, f, index)) return false;
        found = true;
    }
    return found;
}

void validate(const CommandContext& ctx) {
    const uint32_t id = ctx.leseTag;
    const auto d = device(id);
    if (!id || (id & ResponseBit)) invalid("Nur REQUEST-Tags können abgefragt werden");
    if (id == d.data || id == d.index) invalid("Gerätecontainer und Index sind keine Messwerte");
    // Prevent accidental reuse of control operations and standalone parameters.
    // Unknown IDs remain user-defined and must come from a trusted source.
    switch (id) {
        case TAG_EMS_REQ_START_MANUAL_CHARGE: case TAG_EMS_REQ_SET_POWER_SETTINGS:
        case TAG_EMS_REQ_SET_POWER: case TAG_EMS_REQ_START_EMERGENCYPOWER_TEST:
        case TAG_EP_REQ_SET_EP_RESERVE: case TAG_SYS_REQ_SYSTEM_REBOOT:
        case TAG_SYS_REQ_RESTART_APPLICATION:
        case 0x0B000001: case 0x0B000002: case 0x0B000008: case 0x0B000009:
            invalid("Steuerbefehl ist keine Leseabfrage");
        case TAG_EP_PARAM_INDEX: case TAG_EP_PARAM_EP_RESERVE: case TAG_EP_PARAM_EP_RESERVE_ENERGY:
        case TAG_EP_PARAM_EP_RESERVE_MAX_ENERGY: case TAG_PVI_VALUE:
            invalid("Parameter ist kein Messwert");
        case TAG_DB_REQ_HISTORY_TIME_START: case TAG_DB_REQ_HISTORY_TIME_INTERVAL:
        case TAG_DB_REQ_HISTORY_TIME_SPAN: case TAG_DB_REQ_HISTORY_DATA_DAY:
        case TAG_DB_REQ_HISTORY_DATA_WEEK: case TAG_DB_REQ_HISTORY_DATA_MONTH:
        case TAG_DB_REQ_HISTORY_DATA_YEAR: invalid("Historienabfrage über -H verwenden");
        case TAG_BAT_REQ_DCB_INFO: invalid("Zellblockinformationen über -m verwenden");
    }
    if (!d.data && ctx.indexSpecified) invalid("-i oder -b erfordert BAT, PVI, DCDC, PM oder WB");
    if (d.index == TAG_WB_INDEX && ctx.batIndex > 255) invalid("Wallbox-Index maximal 255");
    if (ctx.channelSpecified != (indexedPvi(id) || cells(id)))
        invalid(ctx.channelSpecified ? "Dieser Tag hat keinen Kanal" : "Dieser Tag erfordert --channel N");
    if (indexedPvi(id) && ctx.channel > 255) invalid("PVI-Kanal maximal 255");
}

uint32_t expected(uint32_t id) {
    if (id == TAG_EMS_REQ_GET_SYS_SPECS) return TAG_EMS_GET_SYS_SPECS;
    const auto d = device(id);
    return (d.data ? d.data : id) | ResponseBit;
}

int append(RscpProtocol& p, SRscpValue& root, const CommandContext& ctx) {
    const auto d = device(ctx.leseTag);
    if (!d.data) return p.appendValue(&root, ctx.leseTag);
    SRscpValue group = {};
    p.createContainerValue(&group, d.data);
    int status = d.index == TAG_WB_INDEX
        ? p.appendValue(&group, d.index, uint8_t(ctx.batIndex))
        : p.appendValue(&group, d.index, ctx.batIndex);
    if (status == RSCP::OK) {
        if (indexedPvi(ctx.leseTag)) status = p.appendValue(&group, ctx.leseTag, uint8_t(ctx.channel));
        else if (cells(ctx.leseTag)) status = p.appendValue(&group, ctx.leseTag, ctx.channel);
        else status = p.appendValue(&group, ctx.leseTag);
    }
    if (status == RSCP::OK) status = p.appendValue(&root, group);
    p.destroyValueData(group);
    return status;
}

int unpack(RscpProtocol& p, SRscpValue& reply, const CommandContext& ctx, Handler handle) {
    const auto d = device(ctx.leseTag);
    if (!d.data) return handle(&p, &reply);
    if (reply.dataType != RSCP::eTypeContainer) return -1;
    auto fields = p.getValueAsContainer(&reply);
    auto* value = select(p, fields, d.index, ctx.batIndex, ctx.leseTag | ResponseBit);
    int result = -1;
    if (value && indexedPvi(ctx.leseTag)) {
        if (value->dataType == RSCP::eTypeContainer) {
            auto channel = p.getValueAsContainer(value);
            auto* reading = select(p, channel, TAG_PVI_INDEX, ctx.channel, TAG_PVI_VALUE);
            if (reading && (reading->dataType == RSCP::eTypeFloat32 || reading->dataType == RSCP::eTypeDouble64)) {
                reading->tag = value->tag;
                result = handle(&p, reading);
            }
            p.destroyValueData(channel);
        }
    } else if (value && cells(ctx.leseTag)) {
        result = unpackCells(p, *value, ctx, handle);
    } else if (value) result = handle(&p, value);
    p.destroyValueData(fields);
    if (result < 0) fprintf(stderr, "Geräteindex, Kanal oder Messwert fehlt oder ist ungültig.\n");
    return result;
}
}
