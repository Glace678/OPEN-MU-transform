#pragma once

#include "stdafx.h"

struct CHARACTER_ATTRIBUTE
{
    wchar_t Name[MAX_USERNAME_SIZE + 1]{};
};

extern CHARACTER_ATTRIBUTE* CharacterAttribute;
