#pragma once

#include "Input.h"
#include "RscpProtocol.h"

// Framing rules for -r. Ordinary request IDs come from the file or the CLI.
namespace query {
bool hasIndex(RscpProtocol& p, const std::vector<SRscpValue>& fields, uint32_t tag, uint16_t index);
void validate(const CommandContext& ctx);
uint32_t expected(uint32_t request);
int append(RscpProtocol& p, SRscpValue& root, const CommandContext& ctx);
using Handler = int (*)(RscpProtocol*, SRscpValue*);
int unpack(RscpProtocol& p, SRscpValue& reply, const CommandContext& ctx, Handler handle);
}
