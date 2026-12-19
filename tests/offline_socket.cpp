// Link substitute for SocketConnection.cpp. No network APIs, only synthetic frames.
#include "SocketConnection.h"
#include "RscpProtocol.h"
#include "RscpTags.h"
#include "AES.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <cstring>

namespace {
RscpProtocol protocol;
AES reader, writer;
unsigned char inIV[32], outIV[32];
std::vector<uint8_t> reply;
std::string mode;
int calls = 0;
bool limitsActive = false;
int32_t chargeWatts = 3000, dischargeWatts = 3000;

void respond(SRscpValue &root) {
    SRscpFrameBuffer frame = {};
    assert(protocol.createFrameAsBuffer(&frame, root.data, root.length, true) == 0);
    std::vector<uint8_t> plain(frame.data, frame.data + frame.dataLength);
    protocol.destroyFrameData(frame);
    plain.resize((plain.size() + 31) / 32 * 32);
    size_t pos = reply.size();
    reply.resize(pos + plain.size());
    writer.SetIV(outIV, 32);
    writer.Encrypt(plain.data(), reply.data() + pos, plain.size() / 32);
    memcpy(outIV, reply.data() + reply.size() - 32, 32);
    protocol.destroyValueData(root);
}
}

int SocketConnect(const char *ip, int port) {
    fputs("CONNECT\n", stderr);
    assert(strcmp(ip, "192.0.2.1") == 0 && port == 5033);
    mode = getenv("SCENARIO");
    uint8_t key[32];
    memset(key, 0xff, 32);
    memcpy(key, "fixture", 7);
    memset(inIV, 0xff, 32);
    memset(outIV, 0xff, 32);
    reader.SetParameters(256, 256);
    writer.SetParameters(256, 256);
    reader.StartDecryption(key);
    writer.StartEncryption(key);
    return 17;
}

void SocketClose(int) {}

int SocketSendData(int, const unsigned char *data, int length) {
    if (++calls > 5) { fputs("LOOP\n", stderr); return -1; }
    assert(length > 0 && length % 32 == 0);
    std::vector<uint8_t> plain(length);
    reader.SetIV(inIV, 32);
    reader.Decrypt(data, plain.data(), length / 32);
    memcpy(inIV, data + length - 32, 32);
    SRscpFrame request = {};
    assert(protocol.parseFrame(plain.data(), length, &request) > 0);
    assert(!request.data.empty());
    const uint32_t tag = request.data[0].tag;
    fprintf(stderr, "SEND %08X\n", tag);
    SRscpValue root = {}, child = {};
    protocol.createContainerValue(&root, 0);
    if (mode == "send-error") {
        protocol.destroyFrameData(request);
        return -1;
    }
    if (mode == "auth-timeout") {
        protocol.destroyFrameData(request);
        return length;
    }
    if (tag == TAG_RSCP_REQ_AUTHENTICATION) {
        auto fields = protocol.getValueAsContainer(&request.data[0]);
        assert(fields.size() == 2);
        assert(fields[0].tag == TAG_RSCP_AUTHENTICATION_USER);
        assert(fields[1].tag == TAG_RSCP_AUTHENTICATION_PASSWORD);
        for (const auto& field : fields) assert(protocol.getValueAsString(&field) == "fixture");
        protocol.destroyValueData(fields);
        protocol.appendValue(&root, TAG_RSCP_AUTHENTICATION, uint8_t(mode == "denied" ? 0 : 1));
    } else if (mode == "timeout" || mode == "closed" || mode == "recv-error" ||
               (mode == "watch-stop" && calls == 3)) {
        protocol.destroyFrameData(request);
        return length;
    } else if (mode == "empty") {
        // Empty acknowledgement.
    } else if (mode == "wrong-tag") {
        protocol.appendValue(&root, TAG_EMS_POWER_GRID, int32_t(420));
    } else if (mode == "device-error") {
        protocol.appendErrorValue(&root, TAG_EMS_POWER_PV, RSCP_ERR_NOT_AVAILABLE);
    } else if (mode == "short-error" || mode == "short-bits" || mode == "wide-bits") {
        const uint8_t bytes[] = {1, 2, 3, 4, 5};
        protocol.appendValue(&root, tag | 0x00800000u, bytes, mode == "wide-bits" ? 5 : 1,
                             mode == "short-error" ? RSCP::eTypeError : RSCP::eTypeBitfield);
    } else if (mode == "capture") {
        // For offline catalog audits, inspect the request without assuming a device reply.
        assert(request.data.size() == 1);
        auto dump = [](const SRscpValue& v) {
            unsigned n = v.dataType == RSCP::eTypeUChar8 || v.dataType == RSCP::eTypeUInt16
                ? protocol.getValueAsUInt16(&v) : 0;
            fprintf(stderr, "REQUEST %08X %u %u\n", v.tag, unsigned(v.dataType), n);
        };
        dump(request.data.front());
        if (request.data.front().dataType == RSCP::eTypeContainer) {
            auto fields = protocol.getValueAsContainer(&request.data.front());
            for (const auto& field : fields) dump(field);
            protocol.destroyValueData(fields);
        }
        protocol.appendErrorValue(&root, tag | 0x00800000u, RSCP_ERR_NOT_AVAILABLE);
    } else if (mode == "mixed" || mode == "unavailable" || mode == "partial-denied" || mode == "other-parent") {
        assert(tag == TAG_EMS_REQ_GET_SYS_SPECS);
        protocol.createContainerValue(&child, TAG_EMS_GET_SYS_SPECS);
        for (int n = mode == "unavailable" ? 1 : 0; n <= 1; ++n) {
            SRscpValue item = {};
            protocol.createContainerValue(&item, mode == "other-parent" ? TAG_EMS_GET_POWER_SETTINGS : TAG_EMS_SYS_SPEC);
            protocol.appendValue(&item, TAG_EMS_SYS_SPEC_INDEX, int32_t(n));
            protocol.appendValue(&item, TAG_EMS_SYS_SPEC_NAME, n ? "missing" : "known");
            if (n) protocol.appendErrorValue(&item, TAG_EMS_SYS_SPEC_VALUE_INT, mode == "partial-denied" ? RSCP_ERR_ACCESS_DENIED : RSCP_ERR_NOT_AVAILABLE);
            else protocol.appendValue(&item, TAG_EMS_SYS_SPEC_VALUE_INT, int32_t(4200));
            protocol.appendValue(&child, item);
            protocol.destroyValueData(item);
        }
        protocol.appendValue(&root, child);
    } else if (mode == "frequency") {
        assert(tag == TAG_PVI_REQ_DATA);
        protocol.createContainerValue(&child, TAG_PVI_DATA);
        protocol.appendValue(&child, TAG_PVI_INDEX, uint16_t(0));
        protocol.appendErrorValue(&child, TAG_PVI_REQ_FREQUENCY_UNDER_OVER, RSCP_ERR_NOT_AVAILABLE);
        protocol.appendValue(&root, child);
    } else if (mode == "specs") {
        assert(tag == 0x01000097u);
        protocol.createContainerValue(&child, 0x01800098u);
        protocol.appendValue(&child, TAG_EMS_SYS_SPEC_VALUE_INT, int32_t(4200));
        protocol.appendValue(&root, child);
    } else if (mode == "reserve") {
        assert(tag == TAG_EP_REQ_EP_RESERVE && request.data.front().dataType == RSCP::eTypeNone);
        protocol.createContainerValue(&child, TAG_EP_EP_RESERVE);
        protocol.appendValue(&child, TAG_EP_PARAM_EP_RESERVE, 20.0f);
        protocol.appendValue(&root, child);
    } else if (mode == "emergency") {
        assert(tag == 0x01000073u);
        protocol.appendValue(&root, 0x01800073u, uint8_t(4));
    } else if (mode.find("pvi-") == 0) {
        assert(tag == TAG_PVI_REQ_DATA);
        auto fields = protocol.getValueAsContainer(&request.data.front());
        assert(fields.size() == 2 && fields[0].tag == TAG_PVI_INDEX);
        assert(fields[0].dataType == RSCP::eTypeUInt16 && protocol.getValueAsUInt16(&fields[0]) == 2);
        uint32_t id = mode == "pvi-ac" ? 0x020AC001u : mode == "pvi-temp" ? 0x02000100u : 0x020DC002u;
        assert(fields[1].tag == id && fields[1].dataType == RSCP::eTypeUChar8);
        assert(protocol.getValueAsUChar8(&fields[1]) == 1);
        protocol.destroyValueData(fields);
        protocol.createContainerValue(&child, TAG_PVI_DATA);
        if (mode != "pvi-no-device") protocol.appendValue(&child, TAG_PVI_INDEX, uint16_t(2));
        SRscpValue item = {};
        protocol.createContainerValue(&item, id | 0x00800000u);
        if (mode != "pvi-no-channel")
            protocol.appendValue(&item, TAG_PVI_INDEX, uint8_t(mode == "pvi-wrong" ? 2 : 1));
        if (mode != "pvi-empty") protocol.appendValue(&item, TAG_PVI_VALUE, 312.5f);
        if (mode == "pvi-duplicate") protocol.appendValue(&item, TAG_PVI_VALUE, 314.5f);
        protocol.appendValue(&child, item);
        protocol.destroyValueData(item);
        protocol.appendValue(&root, child);
    } else if (mode.find("cells-") == 0) {
        assert(tag == TAG_BAT_REQ_DATA);
        auto fields = protocol.getValueAsContainer(&request.data.front());
        bool temp = mode == "cells-temp";
        uint32_t id = temp ? 0x03000018u : 0x0300001au;
        assert(fields.size() == 2 && fields[0].tag == TAG_BAT_INDEX);
        assert(fields[1].tag == id && fields[1].dataType == RSCP::eTypeUInt16);
        assert(protocol.getValueAsUInt16(&fields[1]) == 3);
        protocol.destroyValueData(fields);
        protocol.createContainerValue(&child, TAG_BAT_DATA);
        protocol.appendValue(&child, TAG_BAT_INDEX, uint16_t(0));
        SRscpValue list = {};
        protocol.createContainerValue(&list, id | 0x00800000u);
        uint32_t key = temp ? TAG_BAT_DCB_CELL_TEMPERATURE : TAG_BAT_DCB_CELL_VOLTAGE;
        if (mode != "cells-empty") {
            protocol.appendValue(&list, key, temp ? 18.5f : 3.267f);
            if (mode == "cells-error") protocol.appendErrorValue(&list, key, RSCP_ERR_NOT_AVAILABLE);
            else protocol.appendValue(&list, mode == "cells-wrong" ? TAG_BAT_RSOC : key, temp ? 19.0f : 3.268f);
        }
        // A temperature list can be longer than the number of physical sensors.
        if (temp) {
            for (float extra : {0.0f, 0.0f, 0.0f, 3.24f, 3.25f, 3.26f})
                protocol.appendValue(&list, key, extra);
        }
        if (mode == "cells-nested" || mode == "cells-other-block") {
            SRscpValue wrapper = {};
            protocol.createContainerValue(&wrapper, list.tag);
            protocol.appendValue(&wrapper, TAG_BAT_DCB_INDEX, int32_t(mode == "cells-nested" ? 3 : 1));
            list.tag = TAG_BAT_DATA;
            protocol.appendValue(&wrapper, list);
            protocol.appendValue(&child, wrapper);
            protocol.destroyValueData(wrapper);
        } else {
            if (mode == "cells-indexed") protocol.appendValue(&list, TAG_BAT_INDEX, uint16_t(3));
            protocol.appendValue(&child, list);
        }
        protocol.destroyValueData(list);
        protocol.appendValue(&root, child);
    } else if (mode == "meter" || mode == "wallbox" || mode == "dcdc") {
        bool wb = mode == "wallbox";
        assert(tag == uint32_t(wb ? TAG_WB_REQ_DATA : mode == "meter" ? TAG_PM_REQ_DATA : TAG_DCDC_REQ_DATA));
        auto fields = protocol.getValueAsContainer(&request.data.front());
        assert(fields.size() == 2 && fields[0].tag == tag + 1);
        assert(fields[0].dataType == (wb ? RSCP::eTypeUChar8 : RSCP::eTypeUInt16));
        assert(protocol.getValueAsUInt16(&fields[0]) == 2);
        assert(fields[1].tag == uint32_t(wb ? TAG_WB_REQ_PM_ENERGY_L1 :
                                    mode == "meter" ? TAG_PM_REQ_POWER_L1 : TAG_DCDC_REQ_I_BAT));
        assert(fields[1].dataType == RSCP::eTypeNone);
        protocol.createContainerValue(&child, tag | 0x00800000u);
        protocol.appendValue(&child, fields[0]);
        protocol.appendValue(&child, fields[1].tag | 0x00800000u, 42.0);
        protocol.destroyValueData(fields);
        protocol.appendValue(&root, child);
    } else if (mode == "custom-ems") {
        // Synthetic ID defined only in the temporary tag file and this simulator.
        assert(request.data.size() == 1 && tag == 0x01007E57u);
        assert(request.data.front().dataType == RSCP::eTypeNone);
        protocol.appendValue(&root, 0x01807E57u, int32_t(234));
    } else if (mode == "custom-bat") {
        assert(request.data.size() == 1 && tag == TAG_BAT_REQ_DATA);
        auto fields = protocol.getValueAsContainer(&request.data.front());
        assert(fields.size() == 2 && fields[0].tag == TAG_BAT_INDEX);
        assert(protocol.getValueAsUInt16(&fields[0]) == 2);
        assert(fields[1].tag == 0x03007E57u && fields[1].dataType == RSCP::eTypeNone);
        protocol.destroyValueData(fields);
        protocol.createContainerValue(&child, TAG_BAT_DATA);
        protocol.appendValue(&child, TAG_BAT_INDEX, uint16_t(2));
        protocol.appendValue(&child, 0x03807E57u, int32_t(57));
        protocol.appendValue(&root, child);
    } else if (tag == TAG_BAT_REQ_DATA) {
        if (mode == "module-fields") {
            auto fields = protocol.getValueAsContainer(&request.data.front());
            for (const auto& field : fields) fprintf(stderr, "FIELD %08X\n", field.tag);
            protocol.destroyValueData(fields);
        }
        protocol.createContainerValue(&child, TAG_BAT_DATA);
        if (mode == "byte-index") protocol.appendValue(&child, TAG_BAT_INDEX, uint8_t(1));
        else if (mode == "bad-type-index") protocol.appendValue(&child, TAG_BAT_INDEX, false);
        else if (mode != "no-index")
            protocol.appendValue(&child, TAG_BAT_INDEX, uint16_t(mode == "battery" ? 1 : 0));
        if (mode == "two-indices") protocol.appendValue(&child, TAG_BAT_INDEX, uint16_t(0));
        if (mode == "battery" || mode == "wrong-battery") {
            protocol.appendValue(&child, TAG_BAT_REQ_ASOC | 0x00800000u, 95.0f);
        } else if (mode == "missing") {
            protocol.appendValue(&child, TAG_BAT_RSOC, 95.0f);
        } else if (calls == 2) {
            if (mode == "ui-demo") {
                protocol.appendValue(&child, TAG_BAT_RSOC, 64.5f);
                protocol.appendValue(&child, TAG_BAT_REQ_ASOC | 0x00800000u, 96.5f);
                protocol.appendValue(&child, TAG_BAT_CHARGE_CYCLES, uint32_t(234));
            }
            protocol.appendValue(&child, TAG_BAT_DCB_COUNT, uint8_t(mode == "zero" ? 0 : 2));
        } else if (mode == "dcb-error") {
            protocol.appendErrorValue(&child, TAG_BAT_DCB_INFO, RSCP_ERR_NOT_AVAILABLE);
        } else if (mode != "no-progress") {
            SRscpValue info = {};
            protocol.createContainerValue(&info, TAG_BAT_DCB_INFO);
            if (mode == "index32" || mode == "index32-bad")
                protocol.appendValue(&info, TAG_BAT_DCB_INDEX, int32_t(calls - 3 + (mode == "index32" ? 0 : 256)));
            else
                protocol.appendValue(&info, TAG_BAT_DCB_INDEX, uint8_t(mode == "wrong-index" ? 8 : calls - 3));
            if (mode == "ui-demo") {
                protocol.appendValue(&info, TAG_BAT_DCB_SOH, 95.5f);
                protocol.appendValue(&info, TAG_BAT_DCB_CYCLE_COUNT, uint32_t(230));
            }
            if (mode == "nested-error")
                protocol.appendErrorValue(&info, TAG_BAT_DCB_CHARGE_LOW_TEMPERATURE, RSCP_ERR_NOT_AVAILABLE);
            else
                protocol.appendValue(&info, TAG_BAT_DCB_CHARGE_LOW_TEMPERATURE, 15.0f);
            if (mode == "direct") protocol.appendValue(&root, info);
            else protocol.appendValue(&child, info);
            protocol.destroyValueData(info);
        }
        if (mode != "direct" || calls == 2) protocol.appendValue(&root, child);
    } else if (tag == TAG_INFO_REQ_SERIAL_NUMBER) {
        assert(request.data.size() == 3);
        protocol.appendValue(&root, TAG_INFO_SERIAL_NUMBER, "fixture-000");
        protocol.appendValue(&root, TAG_INFO_PRODUCTION_DATE, "2024-01-01");
        protocol.appendValue(&root, TAG_INFO_SW_RELEASE, "v1\"test\\line\n");
    } else if (tag == TAG_PVI_REQ_DATA) {
        protocol.createContainerValue(&child, TAG_PVI_DATA);
        protocol.appendValue(&child, TAG_PVI_INDEX, uint16_t(0));
        protocol.appendValue(&child, TAG_PVI_ON_GRID, true);
        protocol.appendValue(&root, child);
    } else if (tag == TAG_EMS_REQ_BAT_SOC) {
        protocol.appendValue(&root, TAG_EMS_BAT_SOC, uint8_t(37));
    } else if (tag == TAG_EMS_REQ_GET_POWER_SETTINGS && calls >= 3) {
        assert(request.data.size() == 1);
        assert(request.data[0].dataType == RSCP::eTypeNone);
        protocol.createContainerValue(&child, TAG_EMS_GET_POWER_SETTINGS);
        const bool stale = mode == "ack-inverted" || (mode == "ack-late" && calls < 5) ||
                           (mode == "ack-closed" && calls == 3);
        protocol.appendValue(&child, TAG_EMS_POWER_LIMITS_USED, stale ? !limitsActive : limitsActive);
        protocol.appendValue(&child, TAG_EMS_MAX_CHARGE_POWER, chargeWatts);
        if (mode == "ack-invalid")
            protocol.appendValue(&child, TAG_EMS_MAX_DISCHARGE_POWER, true);
        else if (mode != "ack-incomplete")
            protocol.appendValue(&child, TAG_EMS_MAX_DISCHARGE_POWER, dischargeWatts + (mode == "ack-mismatch" || mode == "ack-clamped" ||
                (mode == "ack-late-watts" && calls == 3)));
        protocol.appendValue(&root, child);
        protocol.destroyValueData(child);
    } else if (tag == TAG_EMS_REQ_START_MANUAL_CHARGE || tag == TAG_EMS_REQ_SET_POWER_SETTINGS ||
               tag == TAG_EP_REQ_SET_EP_RESERVE) {
        for (auto& command : request.data) {
            fprintf(stderr, "CONTROL %08X\n", command.tag);
            if (command.tag == TAG_EMS_REQ_START_MANUAL_CHARGE) {
                protocol.appendValue(&root, TAG_EMS_START_MANUAL_CHARGE, mode != "rejected");
                continue;
            }
            if (command.tag == TAG_EP_REQ_SET_EP_RESERVE) {
                auto settings = protocol.getValueAsContainer(&command);
                assert(settings.at(0).tag == TAG_EP_PARAM_INDEX);
                assert(settings.at(1).tag == TAG_EP_PARAM_EP_RESERVE_ENERGY);
                float wh = protocol.getValueAsFloat32(&settings[1]);
                fprintf(stderr, "RESERVE %.1f\n", wh);
                protocol.destroyValueData(settings);
                if (mode == "no-reserve") continue;
                if (mode == "split") {
                    respond(root);
                    protocol.createContainerValue(&root, 0);
                }
                protocol.createContainerValue(&child, TAG_EP_SET_EP_RESERVE);
                if (mode != "empty-ep")
                    protocol.appendValue(&child, TAG_EP_PARAM_EP_RESERVE_ENERGY,
                                         wh + (mode == "different" || mode == "wrong-ep" ? 5.f : 0.f));
            } else {
                assert(command.tag == TAG_EMS_REQ_SET_POWER_SETTINGS);
                if (mode == "partial") continue;
                protocol.createContainerValue(&child, TAG_EMS_SET_POWER_SETTINGS);
                auto settings = protocol.getValueAsContainer(&command);
                for (auto& item : settings) {
                    const uint32_t field = item.tag;
                    if (mode.find("ack-") == 0) {
                        if (field == TAG_EMS_POWER_LIMITS_USED) limitsActive = protocol.getValueAsBool(&item);
                        if (field == TAG_EMS_MAX_CHARGE_POWER) chargeWatts = protocol.getValueAsUInt32(&item);
                        if (field == TAG_EMS_MAX_DISCHARGE_POWER) dischargeWatts = protocol.getValueAsUInt32(&item);
                        if (field == TAG_EMS_POWER_LIMITS_USED && mode == "ack-no-limits") continue;
                        const uint32_t result = field | 0x00800000u;
                        if (mode == "ack-duplicate") protocol.appendValue(&child, result, int8_t(-1));
                        if (mode == "ack-s10" || mode == "ack-clamped") {
                            if (field == TAG_EMS_POWER_LIMITS_USED)
                                protocol.appendValue(&child, field, false);
                            else
                                protocol.appendValue(&child, result, int8_t(1));
                        } else {
                            protocol.appendValue(&child, result, int8_t(mode == "ack-rejected" ? -1 :
                                                                       mode == "ack-unknown" ? 2 : 0));
                        }
                        continue;
                    }
                    if (mode == "empty-power") continue;
                    if (mode == "power-error")
                        protocol.appendErrorValue(&child, field, RSCP_ERR_NOT_AVAILABLE);
                    else if (field == TAG_EMS_POWER_LIMITS_USED) {
                        bool limits = protocol.getValueAsBool(&item);
                        fprintf(stderr, "LIMITS %d\n", int(limits));
                        limitsActive = mode == "different" || limits;
                        protocol.appendValue(&child, field, mode == "old-values" ? !limits : limitsActive);
                    } else {
                        uint32_t watts = protocol.getValueAsUInt32(&item);
                        fprintf(stderr, "POWER %08X %u\n", field, watts);
                        const int32_t effective = int32_t(watts) + (mode == "different");
                        if (field == TAG_EMS_MAX_CHARGE_POWER) chargeWatts = effective;
                        if (field == TAG_EMS_MAX_DISCHARGE_POWER) dischargeWatts = effective;
                        if (mode == "old-values") protocol.appendValue(&child, field, int32_t(3000));
                        else protocol.appendValue(&child, field, uint32_t(effective));
                    }
                }
                protocol.destroyValueData(settings);
            }
            protocol.appendValue(&root, child);
            protocol.destroyValueData(child);
        }
    } else if (mode == "history" || mode.find("history-") == 0 || mode == "excess" || mode == "double-history" || mode == "boundary") {
        auto params = protocol.getValueAsContainer(&request.data[0]);
        assert(params.at(2).tag == TAG_DB_REQ_HISTORY_TIME_SPAN);
        fprintf(stderr, "SPAN %u\n", protocol.getValueAsUInt32(&params[2]));
        uint32_t span = protocol.getValueAsUInt32(&params[2]);
        protocol.destroyValueData(params);
        protocol.createContainerValue(&child, tag | 0x00800000u);
        if (mode == "history" || mode.find("history-") == 0) {
            SRscpValue sum = {};
            protocol.createContainerValue(&sum, TAG_DB_SUM_CONTAINER);
            protocol.appendValue(&sum, TAG_DB_DC_POWER, 3756.f);
            protocol.appendValue(&sum, TAG_DB_BAT_POWER_IN, 7608.f);
            protocol.appendValue(&sum, TAG_DB_BAT_POWER_OUT, 7016.f);
            protocol.appendValue(&sum, TAG_DB_GRID_POWER_OUT, 27092.f);
            protocol.appendValue(&sum, TAG_DB_GRID_POWER_IN, 136.f);
            protocol.appendValue(&sum, TAG_DB_CONSUMPTION, 28176.f);
            protocol.appendValue(&sum, TAG_DB_AUTARKY, 3.85f);
            if (mode == "history-invalid-sum")
                protocol.appendValue(&sum, TAG_DB_CONSUMED_PRODUCTION, std::numeric_limits<float>::quiet_NaN());
            protocol.appendValue(&child, sum);
            protocol.destroyValueData(sum);
        }
        SRscpValue value = {};
        protocol.createContainerValue(&value, TAG_DB_VALUE_CONTAINER);
        if (mode == "history-missing-share")
            protocol.appendValue(&value, TAG_DB_CONSUMED_PRODUCTION, std::numeric_limits<float>::quiet_NaN());
        if (mode == "history-infinite-share")
            protocol.appendValue(&value, TAG_DB_CONSUMED_PRODUCTION, std::numeric_limits<float>::infinity());
        if (mode == "history-invalid-energy")
            protocol.appendValue(&value, TAG_DB_DC_POWER, std::numeric_limits<float>::quiet_NaN());
        else if (mode == "history-error")
            protocol.appendErrorValue(&value, TAG_DB_DC_POWER, RSCP_ERR_NOT_AVAILABLE);
        else
            protocol.appendValue(&value, TAG_DB_DC_POWER, 120.0f);
        int rows = mode == "boundary" ? int(span / 900) + 1 : (mode == "excess" ? 94 : 1);
        for (int i = 0; i < rows; ++i)
            protocol.appendValue(&child, value);
        protocol.destroyValueData(value);
        protocol.appendValue(&root, child);
        if (mode == "double-history") {
            respond(root);
            protocol.createContainerValue(&root, 0);
            protocol.appendValue(&root, child);
        }
    } else {
        protocol.appendValue(&root, TAG_EMS_POWER_PV, int32_t(420));
    }
    protocol.destroyValueData(child);
    protocol.destroyFrameData(request);
    respond(root);
    if (mode == "two" && calls == 2) {
        protocol.createContainerValue(&root, 0);
        protocol.appendValue(&root, TAG_EMS_POWER_PV, int32_t(421));
        respond(root);
    }
    return length;
}

int SocketRecvData(int, unsigned char *buffer, int length) {
    if (mode == "ack-closed" && calls == 4) return 0;
    if (reply.empty()) {
        if (mode == "closed") return 0;
        errno = mode == "recv-error" ? EIO : EAGAIN;
        return -1;
    }
    int n = std::min(int(reply.size()), mode == "fragment" ? 13 : length);
    memcpy(buffer, reply.data(), n);
    reply.erase(reply.begin(), reply.begin() + n);
    return n;
}
