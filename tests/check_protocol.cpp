#include "RscpProtocol.h"
#include <cassert>
#include <cstdio>
#include <zlib.h>

int main() {
    RscpProtocol p;
    SRscpValue item = {};
    assert(p.createValue(&item, 17, uint32_t(420)) == RSCP::OK);
    SRscpFrame original = {};
    assert(p.createFrame(&original, item, true) == RSCP::OK);
    assert(original.data.size() == 1 && original.data[0].data != item.data);
    p.destroyValueData(item);
    assert(p.getValueAsUInt32(&original.data[0]) == 420);

    SRscpFrameBuffer wire = {};
    assert(p.createFrameAsBuffer(&wire, original, true) == RSCP::OK);
    assert(original.CRC == crc32(0, wire.data, wire.dataLength - 4));
    SRscpFrame copy = {};
    assert(p.parseFrame(wire.data, wire.dataLength - 1, &copy) == RSCP::ERR_INVALID_FRAME_LENGTH);
    assert(p.parseFrame(wire.data, wire.dataLength, &copy) == int(wire.dataLength));
    wire.data[wire.dataLength - 1] ^= 1;
    assert(p.parseFrame(wire.data, wire.dataLength, &copy) == RSCP::ERR_INVALID_CRC);
    assert(copy.CRC == original.CRC && p.getValueAsUInt32(&copy.data.at(0)) == 420);
    p.destroyFrameData(copy);
    p.destroyFrameData(wire);
    assert(p.createFrameAsBuffer(&wire, original, false) == RSCP::OK);
    assert(p.parseFrame(wire.data, wire.dataLength, &copy) == int(wire.dataLength));
    assert(copy.CRC == 0 && !copy.header.ctrl.bits.crc);
    p.destroyFrameData(copy);
    p.destroyFrameData(wire);

    SRscpValue root = {};
    p.createContainerValue(&root, 0);
    assert(p.appendValue(&root, 33, original.data) == RSCP::OK);
    auto outer = p.getValueAsContainer(&root);
    assert(outer.size() == 1 && outer[0].tag == 33);
    auto inner = p.getValueAsContainer(&outer[0]);
    assert(inner.size() == 1 && inner[0].tag == 17 && p.getValueAsUInt32(&inner[0]) == 420);
    p.destroyValueData(inner);
    p.destroyValueData(outer);
    std::vector<SRscpValue> partial;
    assert(p.parseData(root.data, root.length - 1, partial) < 0 && partial.empty());
    assert(p.parseData(root.data, 1, partial) < 0 && partial.empty());
    p.destroyValueData(root);
    p.destroyFrameData(original);

    // Independent CRC reference even if header + payload exceeds 65535 bytes.
    std::vector<uint8_t> bytes(65528, 1);
    assert(p.createValue(&item, 88, bytes.data(), bytes.size(), RSCP::eTypeByteArray) == RSCP::OK);
    assert(p.createFrameAsBuffer(&wire, item, true) == RSCP::OK);
    uint32_t crc;
    memcpy(&crc, wire.data + wire.dataLength - 4, 4);
    assert(crc == crc32(0, wire.data, wire.dataLength - 4));
    p.destroyFrameData(wire);
    assert(p.createFrameAsBuffer(&wire, std::vector<SRscpValue>(2,item), true) == RSCP::ERR_DATA_LIMIT_EXCEEDED);
    p.destroyValueData(item);
    bytes.resize(65536);
    assert(p.createValue(&item, 99, bytes.data(), bytes.size(), RSCP::eTypeByteArray) == RSCP::ERR_DATA_LIMIT_EXCEEDED);
    assert(p.createFrameAsBuffer(&wire, bytes.data(), bytes.size(), true) == RSCP::ERR_DATA_LIMIT_EXCEEDED);
    puts("RSCP round trips, boundaries, ownership and CRC: OK");
}
