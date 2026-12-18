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
#include <cstring>

namespace {
RscpProtocol protocol;
AES reader, writer;
unsigned char inIV[32], outIV[32];
std::vector<uint8_t> reply;
std::string mode;
int calls = 0;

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
    } else if (tag == TAG_BAT_REQ_DATA) {
        protocol.createContainerValue(&child, TAG_BAT_DATA);
        protocol.appendValue(&child, TAG_BAT_INDEX, uint16_t(mode == "battery" ? 1 : 0));
        if (mode == "battery" || mode == "wrong-battery") {
            protocol.appendValue(&child, TAG_BAT_REQ_ASOC | 0x00800000u, 95.0f);
        } else if (mode == "missing") {
            protocol.appendValue(&child, TAG_BAT_RSOC, 95.0f);
        } else if (calls == 2) {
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
    } else if (tag == TAG_EMS_REQ_START_MANUAL_CHARGE || tag == TAG_EMS_REQ_SET_POWER_SETTINGS ||
               tag == TAG_EP_REQ_SET_EP_RESERVE) {
        for (auto& command : request.data) {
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
                    if (mode == "empty-power") continue;
                    if (mode == "power-error")
                        protocol.appendErrorValue(&child, field, RSCP_ERR_NOT_AVAILABLE);
                    else if (field == TAG_EMS_POWER_LIMITS_USED) {
                        bool limits = protocol.getValueAsBool(&item);
                        fprintf(stderr, "LIMITS %d\n", int(limits));
                        protocol.appendValue(&child, field, mode == "different" || limits);
                    } else {
                        uint32_t watts = protocol.getValueAsUInt32(&item);
                        fprintf(stderr, "POWER %08X %u\n", field, watts);
                        protocol.appendValue(&child, field, watts + uint32_t(mode == "different"));
                    }
                }
                protocol.destroyValueData(settings);
            }
            protocol.appendValue(&root, child);
            protocol.destroyValueData(child);
        }
    } else if (mode == "history" || mode == "history-error" || mode == "excess" || mode == "double-history" || mode == "boundary") {
        auto params = protocol.getValueAsContainer(&request.data[0]);
        assert(params.at(2).tag == TAG_DB_REQ_HISTORY_TIME_SPAN);
        fprintf(stderr, "SPAN %u\n", protocol.getValueAsUInt32(&params[2]));
        uint32_t span = protocol.getValueAsUInt32(&params[2]);
        protocol.destroyValueData(params);
        protocol.createContainerValue(&child, tag | 0x00800000u);
        if (mode == "history") {
            SRscpValue sum = {};
            protocol.createContainerValue(&sum, TAG_DB_SUM_CONTAINER);
            protocol.appendValue(&sum, TAG_DB_DC_POWER, 3756.f);
            protocol.appendValue(&sum, TAG_DB_BAT_POWER_IN, 7608.f);
            protocol.appendValue(&sum, TAG_DB_BAT_POWER_OUT, 7016.f);
            protocol.appendValue(&sum, TAG_DB_GRID_POWER_OUT, 27092.f);
            protocol.appendValue(&sum, TAG_DB_GRID_POWER_IN, 136.f);
            protocol.appendValue(&sum, TAG_DB_CONSUMPTION, 28176.f);
            protocol.appendValue(&sum, TAG_DB_AUTARKY, 3.85f);
            protocol.appendValue(&child, sum);
            protocol.destroyValueData(sum);
        }
        SRscpValue value = {};
        protocol.createContainerValue(&value, TAG_DB_VALUE_CONTAINER);
        if (mode == "history-error")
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
