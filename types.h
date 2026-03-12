/*
 * types.h
 *
 *  Created on: Feb 24, 2026
 *      Author: Pete
 */

#ifndef TYPES_H_
#define TYPES_H_

#include <stdint.h>
#include <stdbool.h>

/** Shorthand for volatile 32-bit register access. */
#ifndef VUINT32_DEFINED
#define VUINT32_DEFINED
typedef volatile uint32_t       vuint32;
#endif

#endif /* TYPES_H_ */
