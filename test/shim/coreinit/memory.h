#pragma once
#include <stdint.h>
#define OS_SHAREDDATATYPE_FONT_STANDARD 2
int OSGetSharedData(int type, uint32_t flags, void **data, uint32_t *size);  // the font given to the test
