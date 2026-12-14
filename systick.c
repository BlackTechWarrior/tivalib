/**
 * systick.c - SysTick Timer Driver Implementation for TM4C123GH6PM
 *
 * SysTick is a 24-bit down-counter in the ARM Cortex-M4 core.
 * It counts from the reload value down to 0, then reloads and
 * optionally fires an interrupt. The counter wraps every reload+1 ticks.
 *
 * Two clock sources:
 *   SYSTICK_SYSCLK  - system clock (CLK_SRC bit = 1 in STCTRL)
 *   SYSTICK_PIOSC4  - PIOSC / 4 = 4 MHz (CLK_SRC bit = 0), independent
 *                     of whatever clockInit() configured
 *
 * Two entry points:
 *   systickEnable()   - period in milliseconds, reload = (clkHz / 1000) * ms - 1
 *   systickEnableUs() - period in microseconds, reload = (clkHz / 1000000) * us - 1
 *   Both must fit in 24 bits (max 0x00FFFFFF = 16,777,215)
 *
 * Author: Pete
 */

#include <stdint.h>
#include <stdbool.h>
#include "systick.h"
#include "clock.h"
#include "tm4c123gh6pm.h"

// === Private Data ===========================================================

static uint32_t      currentPeriodUs = 0;
static SystickClkSrc currentSrc      = SYSTICK_SYSCLK;

// Register addresses (ARM Cortex-M4 core)
#define STCTRL          NVIC_ST_CTRL_R  //checking if we can use the values directly
#define STRELOAD        (*((vuint32 *)0xE000E014))
#define STCURRENT       (*((vuint32 *)0xE000E018))
#define SYSPRI3         (*((vuint32 *)0xE000ED20))

// STCTRL bit positions
#define STCTRL_COUNT    (1U << 16)  // COUNT flag â€” set when counter hits 0
#define STCTRL_CLK_SRC  (1U << 2)   // 1 = system clock, 0 = PIOSC/4
#define STCTRL_INTEN    (1U << 1)   // Interrupt enable
#define STCTRL_ENABLE   (1U << 0)   // Counter enable

// SYSPRI3: SysTick priority lives in bits 31:29
#define SYSPRI3_TICK_S  29
#define SYSPRI3_TICK_M  (0x7U << 29)

// vuint32 alias (matches gpio.h convention)
typedef volatile uint32_t vuint32;

// === Private Helpers ========================================================

/**
 * Shared enable logic. Takes a pre-computed tick count (before the -1).
 * Both systickEnable() and systickEnableUs() validate and call this.
 */
static SystickStatus systickInit(uint64_t ticks, SystickClkSrc src) {
    uint64_t reload = ticks - 1;

    if (reload > SYSTICK_RMAX) return SYSTICK_ERR_PERIOD_TOO_LONG;

    // Disable while configuring
    systickDisable();

    // Load reload value and clear counter
    STRELOAD  = (uint32_t)reload;
    STCURRENT = 0;

    // Enable with selected clock source
    STCTRL = STCTRL_ENABLE
           | ((src == SYSTICK_SYSCLK) ? STCTRL_CLK_SRC : 0);

    // Interrupt on by default - call systickDisableInterrupt(); to opt out
    systickEnableInterrupt();

    currentSrc = src;

    return SYSTICK_OK;
}

// === Public Functions =======================================================

SystickStatus systickEnable(uint32_t ms, SystickClkSrc src) {
    if (ms == 0) return SYSTICK_ERR_ZERO_PERIOD;

    uint32_t clkHz = (src == SYSTICK_PIOSC4) ? PIOSC4_FREQ : clockGetFreq();

    // ticks = ticks_per_ms * ms
    uint64_t ticks = ((uint64_t)clkHz / 1000) * ms;

    SystickStatus status = systickInit(ticks, src);
    if (status == SYSTICK_OK) currentPeriodUs = (uint32_t)((uint64_t)ms * 1000);
    return status;
}

SystickStatus systickEnableUs(uint32_t us, SystickClkSrc src) {
    if (us == 0) return SYSTICK_ERR_ZERO_PERIOD;

    uint32_t clkHz = (src == SYSTICK_PIOSC4) ? PIOSC4_FREQ : clockGetFreq();

    // ticks = (clkHz * us) / 1,000,000
    // Multiply before divide to preserve precision at low clock rates
    uint64_t ticks = ((uint64_t)clkHz * us) / 1000000;
    if (ticks == 0) return SYSTICK_ERR_ZERO_PERIOD;

    SystickStatus status = systickInit(ticks, src);
    if (status == SYSTICK_OK) currentPeriodUs = us;
    return status;
}

SystickStatus systickEnableRaw(uint32_t reload, SystickClkSrc src) {
    if (reload == 0) return SYSTICK_ERR_ZERO_PERIOD;
    if (reload > SYSTICK_RMAX) return SYSTICK_ERR_PERIOD_TOO_LONG;

    SystickStatus status = systickInit((uint64_t)reload + 1, src);
    if (status != SYSTICK_OK) return status;

    currentPeriodUs = 0;    // unknown â€” user provided raw ticks
    
    return SYSTICK_OK;
}

void systickDisable(void) {
    STCTRL = 0;
    currentPeriodUs = 0;
}

void systickReset(void) {
    // Any write to STCURRENT clears it to 0 and reloads from STRELOAD
    // on the next clock edge. Does not affect STCTRL settings.
    STCURRENT = 0;
}

void systickEnableInterrupt(void) {
    STCTRL |= STCTRL_INTEN;
}

void systickDisableInterrupt(void) {
    STCTRL &= ~STCTRL_INTEN;
}

void systickSetPriority(uint8_t priority) {
    if (priority > 7) priority = 7;
    // Clear bits 31:29, then set new priority
    SYSPRI3 = (SYSPRI3 & ~SYSPRI3_TICK_M)
            | ((uint32_t)(priority & 0x7) << SYSPRI3_TICK_S);
}

bool systickHasCounted(void) {
    // Reading STCTRL clears the COUNT flag â€” bit 16
    return (STCTRL & STCTRL_COUNT) != 0;
}

uint32_t systickGetCount(void) {
    return STCURRENT & SYSTICK_RMAX;
}

uint32_t systickGetPeriod(void) {
    // Returns the current period in microseconds, or 0 if not enabled
    return currentPeriodUs;

}

SystickClkSrc systickGetClockSrc(void) {
    return currentSrc;
}
