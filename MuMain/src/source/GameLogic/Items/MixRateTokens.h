// Purpose: Share the binary recipe token layout with the pure rate evaluator.
// Entry points: MIXRATE_TOKEN and its authored operation codes.
// Collaborators: Mix.bmd loading and MixRateProgram.
// Invariant: Numeric operation codes and struct layout match the legacy format.
#pragma once

namespace SEASON3A
{
enum _MIXRATE_OPS
{
    MRCP_NUMBER = 0,
    MRCP_ADD,  // +
    MRCP_SUB,  // -
    MRCP_MUL,  // *
    MRCP_DIV,  // /
    MRCP_LP,   // (
    MRCP_RP,   // )
    MRCP_INT,  // INT()
    MRCP_MAXRATE = 32,
    MRCP_ITEM,
    MRCP_WING,
    MRCP_EXCELLENT,
    MRCP_EQUIP,
    MRCP_SET,
    MRCP_LEVEL1,
    MRCP_NONJEWELITEM,
    MRCP_LUCKOPT = 64
};

typedef struct _MIXRATE_TOKEN
{
    enum _MIXRATE_OPS op;
    float             value;
} MIXRATE_TOKEN;
}
