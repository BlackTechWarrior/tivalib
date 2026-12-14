
#ifndef MINI_MATH_H
#define MINI_MATH_H

#include <stdint.h>

static inline uint8_t log2(uint32_t mask) {
    if (mask == 0) return 0;
    return 31 - __builtin_clz(mask);
}

#endif