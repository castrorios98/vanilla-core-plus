#pragma once

#include "vcp/compat_abi.h"

/* Harness entry points, not part of the Vanilla Plus ABI. */
typedef void (VCP_ABI_CALL *AbiTestTrace)(uint32_t consumer, const VcpAbiEventV1*);
typedef VcpAbiResult (VCP_ABI_CALL *AbiTestAttach)(VcpAbiQuery, AbiTestTrace);
typedef VcpAbiResult (VCP_ABI_CALL *AbiTestDetach)(void);
