#pragma once

#include <cstdint>

using BYTE = std::uint8_t;
using BOOL = int;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#ifndef MAX_USERNAME_SIZE
#define MAX_USERNAME_SIZE 10
#endif
#ifndef SIZE_PROTOCOLVERSION
#define SIZE_PROTOCOLVERSION 5
#endif
#ifndef SIZE_PROTOCOLSERIAL
#define SIZE_PROTOCOLSERIAL 16
#endif

#include "Core/Globals/_crypt.h"
