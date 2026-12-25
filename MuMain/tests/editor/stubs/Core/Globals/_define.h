// Responsibility: Minimal item/skill dimension constants for isolated editor exporter tests.
// Entry: Included by exporter TUs via target-local stubs/.
// Invariant: Small array sizes keep ASan/UBSan test runs fast while preserving real field layouts.
#pragma once

#ifndef MAX_ITEM
#define MAX_ITEM 4
#endif

#ifndef MAX_SKILLS
#define MAX_SKILLS 4
#endif

#ifndef MAX_ITEM_NAME
#define MAX_ITEM_NAME 30
#endif

#ifndef MAX_SKILL_NAME
#define MAX_SKILL_NAME 32
#endif

#ifndef MAX_CLASS
#define MAX_CLASS 7
#endif

#ifndef MAX_RESISTANCE
#define MAX_RESISTANCE 7
#endif

#ifndef MAX_DUTY_CLASS
#define MAX_DUTY_CLASS 3
#endif
