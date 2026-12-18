/*
 * RscpProtocol.cpp
 *
 *  Created on: 19.05.2014
 *      Author: dikirile
 */

#ifdef __APPLE__
#include <stdlib.h>
#else
#include <malloc.h>
#endif
#include <sys/time.h>
#ifdef WINNT
#include <windows.h>
#endif
#include "RscpProtocol.h"
#include <cstddef>


RscpProtocol::RscpProtocol() {
}

RscpProtocol::~RscpProtocol() {
}

bool RscpProtocol::setHeaderTimestamp(SRscpFrameHeader *frame) {
	// sanity check
	if(frame == NULL) {
		return false;
	}

#if defined(__linux__) || defined(__APPLE__)
	// get timestamp (Linux/macOS)
	struct timeval timeVal;
	if(gettimeofday(&timeVal, NULL) != 0) return false;
	// set frame timestamp
	frame->timestamp.seconds = timeVal.tv_sec;
	frame->timestamp.nanoseconds = timeVal.tv_usec * 1000;
#elif defined(WINNT)
	// calculate timestamp in nano seconds
	FILETIME ftNow;
	GetSystemTimeAsFileTime(&ftNow);
	uint64_t u64Now = (uint64_t)ftNow.dwLowDateTime | ((uint64_t)(ftNow.dwHighDateTime) << 32ULL);
	u64Now = (u64Now - 116444736000000000ULL) * 100;
	// set frame timestamp
	frame->timestamp.seconds = u64Now / 1000000000;
	frame->timestamp.nanoseconds = u64Now % 1000000000;
#else
#warning No time source is available.
	// unknown
	frame->timestamp.seconds = 0;
	frame->timestamp.nanoseconds = 0;
#endif

	return true;
}

uint32_t RscpProtocol::calculateCRC32(const uint8_t *data, uint32_t length) {
    static const uint32_t crc_table[] = {
      0x4DBDF21C, 0x500AE278, 0x76D3D2D4, 0x6B64C2B0,
      0x3B61B38C, 0x26D6A3E8, 0x000F9344, 0x1DB88320,
      0xA005713C, 0xBDB26158, 0x9B6B51F4, 0x86DC4190,
      0xD6D930AC, 0xCB6E20C8, 0xEDB71064, 0xF0000000
    };
	uint32_t crc = 0;
    for(uint32_t n = 0; n < length; n++) {
        crc = (crc >> 4) ^ crc_table[(crc ^ (data[n] >> 0)) & 0x0F];  /* lower nibble */
        crc = (crc >> 4) ^ crc_table[(crc ^ (data[n] >> 4)) & 0x0F];  /* upper nibble */
	}
	return crc;
}

int32_t RscpProtocol::getFrameLength(const uint8_t * data, const uint32_t & length) {
	// validate input
	if(data == NULL) {
		return RSCP::ERR_INVALID_INPUT;
	}
	// first the length must at least be of the header size
	if(length < sizeof(SRscpFrameHeader)) {
		return RSCP::ERR_INVALID_FRAME_LENGTH;
	}
	// check the header information for length
	SRscpFrameHeader header;
	memcpy(&header, data, sizeof(header));

	if(header.magic != RSCP::MAGIC) {
		return RSCP::ERR_INVALID_MAGIC;
	}
	// check the frame version number
	if(header.ctrl.bits.version != RSCP::VERSION) {
		return RSCP::ERR_PROT_VERSION_MISMATCH;
	}
	// calculate the expected frame length
	int32_t frameLength = sizeof(SRscpFrameHeader) + header.dataLength + ((header.ctrl.bits.crc != 0) ? sizeof(uint32_t) : 0);
	return frameLength;
}

namespace {
constexpr size_t valueHeader = offsetof(SRscpValue, data);
static_assert(valueHeader == 7 && sizeof(SRscpFrameHeader) == 18, "RSCP wire format");

// Serialize the packed fields only. The data pointer is never part of a frame.
int encode(const std::vector<SRscpValue>& values, std::vector<uint8_t>& bytes) {
    size_t size = 0;
    for (const auto& value : values) {
        if (value.length && !value.data) return RSCP::ERR_INVALID_INPUT;
        if (valueHeader + value.length > UINT16_MAX - size) return RSCP::ERR_DATA_LIMIT_EXCEEDED;
        size += valueHeader + value.length;
    }
    bytes.resize(size);
    size_t pos = 0;
    for (const auto& value : values) {
        memcpy(bytes.data() + pos, &value, valueHeader);
        pos += valueHeader;
        if (value.length) memcpy(bytes.data() + pos, value.data, value.length);
        pos += value.length;
    }
    return RSCP::OK;
}
}

int32_t RscpProtocol::serialize(SRscpFrameBuffer* buffer, SRscpFrameHeader header,
                                const uint8_t* data, uint16_t length, bool crc) {
    if (!buffer || (length && !data)) return RSCP::ERR_INVALID_INPUT;
    header.magic = RSCP::MAGIC;
    header.ctrl.bits.version = RSCP::VERSION;
    header.ctrl.bits.crc = crc;
    header.dataLength = length;
    const size_t size = sizeof(header) + length;
    buffer->dataLength = size + (crc ? sizeof(uint32_t) : 0);
    buffer->data = static_cast<uint8_t*>(malloc(buffer->dataLength));
    if (!buffer->data) return RSCP::ERR_NO_MEMORY;
    memcpy(buffer->data, &header, sizeof(header));
    if (length) memcpy(buffer->data + sizeof(header), data, length);
    if (crc) {
        uint32_t checksum = calculateCRC32(buffer->data, size);
        memcpy(buffer->data + size, &checksum, sizeof(checksum));
    }
    return RSCP::OK;
}

int32_t RscpProtocol::createFrameAsBuffer(SRscpFrameBuffer* buffer, const uint8_t* data, size_t length, bool crc) {
    if (length > UINT16_MAX) return RSCP::ERR_DATA_LIMIT_EXCEEDED;
    SRscpFrameHeader header = {};
    if (!setHeaderTimestamp(&header)) return RSCP::ERR_INVALID_INPUT;
    return serialize(buffer, header, data, length, crc);
}

int32_t RscpProtocol::createFrameAsBuffer(SRscpFrameBuffer* buffer, const SRscpValue& data, bool crc) {
    return createFrameAsBuffer(buffer, std::vector<SRscpValue>{data}, crc);
}

int32_t RscpProtocol::createFrameAsBuffer(SRscpFrameBuffer* buffer, const std::vector<SRscpValue>& data, bool crc) {
    std::vector<uint8_t> bytes;
    int result = encode(data, bytes);
    if (result < 0) return result;
    return createFrameAsBuffer(buffer, bytes.data(), bytes.size(), crc);
}

int32_t RscpProtocol::createFrameAsBuffer(SRscpFrameBuffer* buffer, const SRscpFrame& frame, bool crc) {
    std::vector<uint8_t> bytes;
    int result = encode(frame.data, bytes);
    if (result < 0) return result;
    return serialize(buffer, frame.header, bytes.data(), bytes.size(), crc);
}

int32_t RscpProtocol::createFrame(SRscpFrame* frame, const SRscpValue& data, bool crc) {
    return createFrame(frame, std::vector<SRscpValue>{data}, crc);
}

int32_t RscpProtocol::createFrame(SRscpFrame* frame, const std::vector<SRscpValue>& data, bool crc) {
    if (!frame) return RSCP::ERR_INVALID_INPUT;
    // Use the same byte representation for CRC and for the independently owned copy.
    SRscpFrameBuffer buffer = {};
    int result = createFrameAsBuffer(&buffer, data, crc);
    if (result < 0) return result;
    result = parseFrame(buffer.data, buffer.dataLength, frame);
    destroyFrameData(buffer);
    return result < 0 ? result : RSCP::OK;
}

bool RscpProtocol::allocateMemory(SRscpValue* value, size_t size)  {
	// sanity check
	if(value == NULL) {
		return false;
	}
	// if no data is allocated yet -> allocate full size
	if(value->data == NULL) {
		if(size == 0) {
			return true;
		}
		value->data = (uint8_t *) malloc(size);
		return (value->data != NULL);
	}
	else {
		// if data is already allocated -> reallocate to the correct size
		uint8_t *ucTmp = (uint8_t *) realloc(value->data, size);
		if(ucTmp != NULL) {
			value->data = ucTmp;
			return true;
		}
	}
	return false;
}

int32_t RscpProtocol::parseFrame(const uint8_t* data, const uint32_t& length, SRscpFrame* frame) {
    if (!frame) return RSCP::ERR_INVALID_INPUT;
    int size = getFrameLength(data, length);
    if (size < 0) return size;
    if (uint32_t(size) > length) return RSCP::ERR_INVALID_FRAME_LENGTH;
    SRscpFrameHeader header;
    memcpy(&header, data, sizeof(header));
    uint32_t crc = 0;
    if (header.ctrl.bits.crc) {
        memcpy(&crc, data + size - sizeof(crc), sizeof(crc));
        if (crc != calculateCRC32(data, size - sizeof(crc))) return RSCP::ERR_INVALID_CRC;
    }
    int result = parseData(data + sizeof(header), header.dataLength, frame->data);
    if (result < 0) return result;
    frame->header = header;
    frame->CRC = crc;
    return size;
}

int32_t RscpProtocol::parseData(const uint8_t* data, const uint32_t& length, std::vector<SRscpValue>& values) {
    if (!data && length) return RSCP::ERR_INVALID_INPUT;
    if (length > UINT16_MAX) return RSCP::ERR_DATA_LIMIT_EXCEEDED;
    std::vector<SRscpValue> parsed;
    size_t pos = 0;
    while (pos < length) {
        SRscpValue value = {};
        if (length - pos < valueHeader) {
            destroyValueData(parsed);
            return RSCP::ERR_INVALID_INPUT;
        }
        memcpy(&value, data + pos, valueHeader);
        pos += valueHeader;
        if (value.length > length - pos) {
            destroyValueData(parsed);
            return RSCP::ERR_INVALID_INPUT;
        }
        if (!allocateMemory(&value, value.length)) {
            destroyValueData(parsed);
            return RSCP::ERR_NO_MEMORY;
        }
        if (value.length) memcpy(value.data, data + pos, value.length);
        parsed.push_back(value);
        pos += value.length;
    }
    destroyValueData(values);
    values.swap(parsed);
    return pos;
}

std::string RscpProtocol::getValueAsString(const SRscpValue* value) {
	// sanity check
	std::string strValue;
	if((value == NULL) || (value->data == NULL)) {
		return strValue;
	}
	// extract only the bytes that are defined by the length
	strValue.assign((char*)value->data, value->length);
	return strValue;
}

int32_t RscpProtocol::createValue(SRscpValue* response, const SRscpTag & tag, const uint8_t * data, size_t dataLength, const uint8_t &dataType) {
	// sanity check
	if(response == NULL || (dataLength && !data)) {
		return RSCP::ERR_INVALID_INPUT;
	}
	// reset the memory of the response value to zero
	memset(response, 0, sizeof(SRscpValue));
	// calculate the new tag size
	size_t newTagLength = dataLength;
	// check boundaries
	if(newTagLength > UINT16_MAX - valueHeader) {
		return RSCP::ERR_DATA_LIMIT_EXCEEDED;
	}
	// re-allocate the structure memory
	if(allocateMemory(response, newTagLength) == false) {
		return RSCP::ERR_NO_MEMORY;
	}
	// copy data
	response->tag = tag;
	response->dataType = dataType;
	response->length = dataLength;
	// copy into the position of the data pointer
	if(response->length > 0) {
		memcpy(response->data, data, dataLength);
	}
	return RSCP::OK;
}

int32_t RscpProtocol::createValue(SRscpValue* response, const SRscpTag& tag, const std::vector<SRscpValue>& values) {
    std::vector<uint8_t> bytes;
    int result = encode(values, bytes);
    if (result < 0) return result;
    return createValue(response, tag, bytes.data(), bytes.size(), RSCP::eTypeContainer);
}

int32_t RscpProtocol::appendValue(SRscpValue* response, const SRscpTag& tag, const uint8_t* data,
                                  size_t length, const uint8_t& type) {
    if (length > UINT16_MAX - valueHeader) return RSCP::ERR_DATA_LIMIT_EXCEEDED;
    SRscpValue value = {};
    value.tag = tag;
    value.dataType = type;
    value.length = length;
    value.data = const_cast<uint8_t*>(data); // borrowed only for encode()
    return appendValue(response, value);
}

int32_t RscpProtocol::appendValue(SRscpValue* response, const SRscpTag& tag, const std::vector<SRscpValue>& values) {
    std::vector<uint8_t> bytes;
    int result = encode(values, bytes);
    if (result < 0) return result;
    return appendValue(response, tag, bytes.data(), bytes.size(), RSCP::eTypeContainer);
}

int32_t RscpProtocol::appendValue(SRscpValue* response, const std::vector<SRscpValue>& values) {
    if (!response) return RSCP::ERR_INVALID_INPUT;
    std::vector<uint8_t> bytes;
    int result = encode(values, bytes);
    if (result < 0 || bytes.empty()) return result;
    const size_t length = response->length + bytes.size();
    if (length > UINT16_MAX - valueHeader) return RSCP::ERR_DATA_LIMIT_EXCEEDED;
    if (!allocateMemory(response, length)) return RSCP::ERR_NO_MEMORY;
    memcpy(response->data + response->length, bytes.data(), bytes.size());
    response->length = length;
    return RSCP::OK;
}

int32_t RscpProtocol::destroyValueData(SRscpValue * value) {
	if(value == NULL) {
		return RSCP::ERR_INVALID_INPUT;
	}
	if(value->data != NULL) {
		free(value->data);
		value->data = NULL;
	}
	return RSCP::OK;
}

int32_t RscpProtocol::destroyValueData(std::vector<SRscpValue> & value) {
	for(size_t i = 0; i < value.size(); ++i) {
		destroyValueData(value[i]);
	}
	value.clear();
	return RSCP::OK;
}

int32_t RscpProtocol::destroyFrameData(SRscpFrame * frame) {
	if(frame == NULL) {
		return RSCP::ERR_INVALID_INPUT;
	}
	return destroyValueData(frame->data);
}

int32_t RscpProtocol::destroyFrameData(SRscpFrameBuffer * frameBuffer) {
	if(frameBuffer == NULL) {
		return RSCP::ERR_INVALID_INPUT;
	}
	if(frameBuffer->data != NULL) {
		free(frameBuffer->data);
		frameBuffer->data = NULL;
	}
	return RSCP::OK;
}
