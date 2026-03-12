/**
 * clock.h - System Clock Driver API for TM4C123GH6PM
 *
 * Owns all clock-related SYSCTL registers: RCC, RCC2, DSLPCLKCFG, MOSCCTL.
 * Uses RCC2 with DIV400 for full 400 MHz PLL range.
 *
 * Supported run-mode frequencies:
 *   - 30000 Hz (LFIOSC, low-power)
 *   - 1 MHz to 16 MHz (MOSC with divisor, must divide 16 MHz evenly)
 *   - Above 16 MHz to 80 MHz (MOSC + PLL, must divide 400 MHz evenly)
 *
 * Also provides:
 *   - PWM clock divider (RCC bits 20:17)
 *   - Deep sleep clock configuration (DSLPCLKCFG)
 *   - MOSC failure detection and automatic PIOSC fallback (MOSCCTL)
 *
 * Usage:
 *   if (clockInit(MHZ(80)) != CLOCK_OK) { // handle error }
 *   uint32_t freq = clockGetFreq();
 *   Or you can just use it directly
 * 
 * Note: 
 * 1. After configuring 'clockInit()' at run time, reconfigure any peripherals 
 *    that depend on the clock frequency (e.g., SysTick) to ensure correct timing.
 * 
 * 2. The USB controller requires an active PLL. Switching to a non-PLL path 
 *    (LFIOSC or direct MOSC) while USB is running will disable USB communication
 * 
 * 3. To use SYSTICK_CLK_SRC use the clockGetFreq() function to get the 
 *    current clock frequency after calling clockInit(). If you plan of using your
 *    version of clock.h, just create a function with the same signature as clockGetFreq() 
 *    that returns the current clock frequency. Could just be a hardcoded value.
 * 
 *
 * Author: Pete
 */
#ifndef CLOCK_H
#define CLOCK_H

#include "types.h"

// === Frequency Helpers ======================================================

/** Convert a value to Hz.  clockInit(MHZ(80));  ->  clockInit(80000000) */
#define MHZ(f)  ((f) * 1000000U)

/** Convert a value to Hz.  clockInit(KHZ(500)); ->  clockInit(500000) */
#define KHZ(f)  ((f) * 1000U)

// === Status Codes ===========================================================

typedef enum {
    CLOCK_OK = 0,           // Configuration succeeded
    CLOCK_INVALID_FREQ,     // Requested frequency is not achievable
    CLOCK_ERR_MOSC_TIMEOUT, // MOSC failed to stabilize (check crystal)
    CLOCK_ERR_PLL_TIMEOUT   // PLL failed to lock
} ClockStatus;

// === Public Functions =======================================================

/** 
 *  Enable a peripheral clock gate. 
 *  To be used by peripheral drivers that need to enable their clock. 
 *    clockEnable(&SYSCTL_RCGCGPIO_R, &SYSCTL_PRGPIO_R, port);  // Enable GPIO port clock
 */
void clockEnable(vuint32 *rcgc, vuint32 *pr, uint8_t bit);

/**
 * Configure the system clock to the requested frequency in Hz.
 * Returns CLOCK_INVALID_FREQ if the frequency cannot be achieved.
 *   clockInit(MHZ(80));      // 80 MHz via PLL
 *   clockInit(MHZ(16));      // 16 MHz direct from MOSC
 *   clockInit(KHZ(30));      // 30 kHz low-power oscillator
 */
ClockStatus clockInit(uint32_t freqHz);

/**
 * This is the explicit version of clockInit() that sets the PIOSC as the source.
 * If you don't call clockInit() at all, the system defaults to 16 MHz from the PIOSC.
*/
void clockInitPiosc(void); 

/**
 * Returns the current system clock frequency in Hz.
 * Defaults to 16 MHz (PIOSC) if clockInit() has not been called.
 */
uint32_t clockGetFreq(void);

// === PWM Clock Divider =====================================================

/** PWM clock divider values. The PWM module can optionally run from a
 *  divided system clock. Set before initializing the PWM driver. */
typedef enum {
    PWM_DIV_2 = 0,     // SysClk / 2
    PWM_DIV_4,          // SysClk / 4
    PWM_DIV_8,          // SysClk / 8
    PWM_DIV_16,         // SysClk / 16
    PWM_DIV_32,         // SysClk / 32
    PWM_DIV_64,         // SysClk / 64
    PWM_DIV_NONE        // No divider — PWM runs at SysClk
} ClockPwmDiv;

/**
 * Set the PWM clock divider in RCC. Call before PWM init.
 * PWM_DIV_NONE disables the divider (PWM runs at full SysClk).
 *   clockSetPWMDiv(PWM_DIV_64);    // PWM clock = SysClk / 64
 *   clockSetPWMDiv(PWM_DIV_NONE);  // PWM clock = SysClk
 */
void clockSetPWMDiv(ClockPwmDiv div);

// === MOSC Failure Detection ================================================

/**
 * Enable crystal validation and automatic PIOSC fallback.
 * If the MOSC fails or stalls, hardware switches to PIOSC and triggers
 * a MOSC failure interrupt (SYSCTL interrupt, IRQ 28).
 * Call after clockInit() on any MOSC-based configuration.
 *   clockEnableMoscMonitor();
 */
void clockEnableMoscMonitor(void);

/**
 * Disable MOSC failure monitoring. Default state at reset.
 */
void clockDisableMoscMonitor(void);

#endif