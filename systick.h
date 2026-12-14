/**
 * systick.h - SysTick Timer Driver API for TM4C123GH6PM
 *
 * Simple periodic timer using the ARM Cortex-M4 SysTick.
 * Depends on clock.h for automatic frequency detection.
 *
 * Usage:
 *   clockInit(MHZ(80));
 *   if (systickEnable(MS(1), SYSTICK_SYSCLK) != SYSTICK_OK) { // handle error }
 *
 * The interrupt is enabled by default â€” provide a SysTick_Handler.
 * For polled mode, call systickDisableInterrupt() after enable.
 *
 * Author: Pete
 */

#ifndef SYSTICK_H
#define SYSTICK_H

#include "types.h"


// === Time Unit Helpers =======================================================

/** Self-documenting millisecond value.  systickEnable(MS(1), src);   */
#define MS(t)   (t)

/** Convert seconds to milliseconds.    systickEnable(S(2), src);    */
#define S(t)    ((t) * 1000U)

// === Private Constants ======================================================
#define PIOSC4_FREQ 4000000U  // PIOSC is 16 MHz, divided by 4 for SysTick option

// === Clock Source ============================================================

typedef enum {
    SYSTICK_SYSCLK = 0,    // System clock (from clockGetFreq())
    SYSTICK_PIOSC4          // PIOSC / 4, always 4 MHz
} SystickClkSrc;


// === Status Codes ============================================================

typedef enum {
    SYSTICK_OK = 0,                 // Configuration succeeded
    SYSTICK_ERR_PERIOD_TOO_LONG,    // Reload value exceeds 24-bit max
    SYSTICK_ERR_ZERO_PERIOD         // Period of 0 was passed in
} SystickStatus;

#define SYSTICK_RMAX 0xFFFFFF       //MAX value of systick reload counter
#define SYSTICK_DIFF(before, after) (((before) - (after)) & SYSTICK_RMAX)

// === Core Functions ==========================================================

/**
 * Enable SysTick with a period in milliseconds and a clock source.
 * Interrupt is enabled by default - use systickDisableInterrupt() to opt out.
 *   systickEnable(MS(1), SYSTICK_SYSCLK);     // 1 ms tick at system clock
 *   systickEnable(MS(100), SYSTICK_PIOSC4);   // 100 ms tick at 4 MHz
 *   systickEnable(S(2), SYSTICK_SYSCLK);      // 2 second tick (if fits 24-bit)
 */
SystickStatus systickEnable(uint32_t ms, SystickClkSrc src);

/**
 * Enable SysTick with a period in microseconds and a clock source.
 * For sub-millisecond precision (e.g. fast sampling, motor control).
 * At 80 MHz the max period is ~209 ms (16,777,215 / 80 Âµs).
 *   systickEnableUs(500, SYSTICK_SYSCLK);     // 500 Âµs tick
 *   systickEnableUs(100, SYSTICK_PIOSC4);     // 100 Âµs tick at 4 MHz
 */
SystickStatus systickEnableUs(uint32_t us, SystickClkSrc src);


/**
 * Enable SysTick with a raw reload value and a clock source.
 * Escape hatch for users who want direct control over the reload register.
 * The period is (reload) clock ticks.
 *   systickEnableRaw(79999, SYSTICK_SYSCLK);  // 80,000 ticks = 1 ms at 80 MHz
 *   systickEnableRaw(clockGetFreq() / 1000 - 1, SYSTICK_SYSCLK); // TivaWare style
 */
SystickStatus systickEnableRaw(uint32_t reload, SystickClkSrc src);

// === Extra Functions ======================================================

/** Stop the SysTick timer completely. */
void systickDisable(void);

/**
 * Reset the counter to the reload value mid-countdown.
 * Does not change the period, clock source, or interrupt settings.
 *   systickReset();    // restart countdown from reload value
 */
void systickReset(void);

/** Re-enable the SysTick interrupt after disabling it. */
void systickEnableInterrupt(void);

/** Disable the SysTick interrupt (for polled mode). */
void systickDisableInterrupt(void);

/**
 * Set SysTick interrupt priority (0â€“7, 0 is highest).
 *   systickSetPriority(3);
 */
void systickSetPriority(uint8_t priority);

/**
 * Check if SysTick has counted to 0 since last read.
 * Reading this clears the flag â€” suitable for polled loops.
 *   while (!systickHasCounted()) {}
 */
bool systickHasCounted(void);

/**
 * Read the raw 24-bit down-counter value.
 *   uint32_t remaining = systickGetCount();
 */
uint32_t systickGetCount(void);

/**
 * Get the current period in microseconds or milliseconds, depending on the unit.
 * Returns 0 if SysTick is not currently enabled.
 *   uint32_t periodMs = systickGetPeriod(SYSTICK_PERIOD_MS);
 */
uint32_t systickGetPeriod(void);

/** Get the current clock source. 
*/
SystickClkSrc systickGetClockSrc(void);

#endif
