/**
 * clock.c - System Clock Driver Implementation for TM4C123GH6PM
 *
 * Owns all clock-related SYSCTL registers:
 *   RCC / RCC2     — run-mode clock source, PLL, system divider, PWM divider
 *   MOSCCTL        — MOSC failure detection and automatic PIOSC fallback
 *
 * Three run-mode clock paths:
 *   Path 1: LFIOSC — 30 kHz low-power, PLL off, MOSC disabled
 *   Path 2: MOSC direct — 1–16 MHz via SYSDIV2, PLL off
 *   Path 3: MOSC + PLL — 17–80 MHz via 400 MHz PLL with DIV400
 *
 * Author: Pete
 */

#include <stdint.h>
#include <stdbool.h>
#include "clock.h"
#include "tm4c123gh6pm.h"

// === Private Data ===========================================================

static uint32_t currentFreq = 16000000;     // PIOSC at reset

// === Private Constants ======================================================

#define PLL_FREQ        400000000
#define MOSC_FREQ       16000000
#define LFIOSC_FREQ     30000

// RCC2 bit positions
#define RCC2_USERCC2    (1U << 31)  // Override RCC with RCC2
#define RCC2_DIV400     (1U << 30)  // Divide from 400 MHz (not 200 MHz)
#define RCC2_SYSDIV2_S  22          // SYSDIV2 shift (bits 28:22 with DIV400)
#define RCC2_PWRDN2     (1U << 13)  // PLL power down
#define RCC2_BYPASS2    (1U << 11)  // Bypass PLL (run from raw oscillator)
#define RCC2_OSCSRC2_S  4           // Oscillator source field shift (bits 6:4)

// Oscillator source values for RCC2 bits 6:4
#define OSCSRC_MOSC     0x0         // Main oscillator (external crystal)
#define OSCSRC_PIOSC    0x1         // Precision internal (16 MHz)
#define OSCSRC_LFIOSC   0x3         // Low-frequency internal (30 kHz)

// RCC PWM divider fields
#define RCC_USEPWMDIV   (1U << 20)      // Enable PWM clock divider
#define RCC_PWMDIV_M    (0x7U << 17)    // PWM divider mask (bits 19:17)
#define RCC_PWMDIV_S    17              // PWM divider shift

// MOSCCTL register (0x400FE07C) — MOSC control
#define MOSCCTL         (*((volatile uint32_t *)0x400FE07C))
#define MOSCCTL_CVAL    (1U << 0)   // Clock validation enable
#define MOSCCTL_MOSCIM  (1U << 1)   // MOSC failure action (1 = interrupt, 0 = reset)
#define MOSCCTL_NOXTAL  (1U << 2)   // No crystal attached

// Timeout for MOSC stabilization and PLL lock (in polling iterations).
#define CLOCK_TIMEOUT   100000

// === Private Helpers ========================================================

/** Wait for MOSC to stabilize. Returns true on success, false on timeout. */
static bool waitMoscReady(void) {
    SYSCTL_MISC_R = SYSCTL_MISC_MOSCPUPMIS;
    uint32_t timeout = CLOCK_TIMEOUT;
    while (!(SYSCTL_RIS_R & SYSCTL_RIS_MOSCPUPRIS)) {
        if (--timeout == 0) return false;
    }
    return true;
}

/** Wait for PLL to lock. Returns true on success, false on timeout. */
static bool waitPllLock(void) {
    SYSCTL_MISC_R = SYSCTL_MISC_PLLLMIS;
    uint32_t timeout = CLOCK_TIMEOUT;
    while (!(SYSCTL_RIS_R & SYSCTL_RIS_PLLLRIS)) {
        if (--timeout == 0) return false;
    }
    return true;
}

// === Private Helpers (MOSC setup) ===========================================

/** Enable MOSC and set crystal to 16 MHz. Call waitMoscReady() after. */
static void moscEnable(void) {
    SYSCTL_RCC_R &= ~SYSCTL_RCC_MOSCDIS;
    SYSCTL_RCC_R = (SYSCTL_RCC_R & ~SYSCTL_RCC_XTAL_M)
                 | SYSCTL_RCC_XTAL_16MHZ;
}

// === Public Functions =======================================================

void clockEnable(vuint32 *rcgc, vuint32 *pr, uint8_t bit) {
    // Check if the peripheral is already ready
    if (!(*pr & (1 << bit))) {

        // If not, set the peripheral clock bit
        *rcgc |= (1 << bit);

        // Wait for the peripheral to be ready
        while (!(*pr & (1 << bit))) {}

    }
}

void clockInitPiosc(void) {
    // Bypass PLL, power down PLL, select PIOSC
    SYSCTL_RCC2_R = RCC2_USERCC2
                  | RCC2_BYPASS2
                  | RCC2_PWRDN2
                  | (OSCSRC_PIOSC << RCC2_OSCSRC2_S);

    // Disable MOSC to save power
    SYSCTL_RCC_R |= SYSCTL_RCC_MOSCDIS;

    currentFreq = 16000000;
}

ClockStatus clockInit(uint32_t freqHz) {

    // === Path 1: LFIOSC at 30 kHz ==========================================
    if (freqHz == LFIOSC_FREQ) {
        // Bypass PLL, power down PLL, select LFIOSC
        SYSCTL_RCC2_R = RCC2_USERCC2
                      | RCC2_BYPASS2
                      | RCC2_PWRDN2
                      | (OSCSRC_LFIOSC << RCC2_OSCSRC2_S);

        // Disable MOSC to save power
        SYSCTL_RCC_R |= SYSCTL_RCC_MOSCDIS;

        currentFreq = LFIOSC_FREQ;
        return CLOCK_OK;
    }

    // === Path 2: MOSC direct (1 MHz to 16 MHz) =============================
    if (freqHz >= 1000000 && freqHz <= MOSC_FREQ) {
        // MOSC must divide evenly to the target
        if (MOSC_FREQ % freqHz != 0) return CLOCK_INVALID_FREQ;

        uint32_t divisor = MOSC_FREQ / freqHz;
        if (divisor < 1 || divisor > 16) return CLOCK_INVALID_FREQ;

        // Enable MOSC and set crystal value to 16 MHz
        moscEnable();
        if (!waitMoscReady()) return CLOCK_ERR_MOSC_TIMEOUT;

        if (divisor == 1) {
            // 16 MHz direct — no system divider needed
            SYSCTL_RCC_R &= ~SYSCTL_RCC_USESYSDIV;

            SYSCTL_RCC2_R = RCC2_USERCC2
                          | RCC2_BYPASS2
                          | RCC2_PWRDN2
                          | (OSCSRC_MOSC << RCC2_OSCSRC2_S);
        } 
        
        else {
            // Divided MOSC — SYSDIV2 bits 28:23 divide by (SYSDIV2 + 1)
            // DIV400 is NOT set, so shift is 23 (not 22)
            SYSCTL_RCC_R |= SYSCTL_RCC_USESYSDIV;

            SYSCTL_RCC2_R = RCC2_USERCC2
                          | RCC2_BYPASS2
                          | RCC2_PWRDN2
                          | ((divisor - 1) << 23)
                          | (OSCSRC_MOSC << RCC2_OSCSRC2_S);
        }

        currentFreq = freqHz;
        return CLOCK_OK;
    }

    // === Path 3: MOSC + PLL (above 16 MHz, up to 80 MHz) ===================
    if (freqHz > MOSC_FREQ && freqHz <= 80000000) {
        // 400 MHz PLL must divide evenly to the target
        if (PLL_FREQ % freqHz != 0) return CLOCK_INVALID_FREQ;

        uint32_t divisor = PLL_FREQ / freqHz;

        // Minimum divisor is 5 → max output is 80 MHz
        if (divisor < 5) return CLOCK_INVALID_FREQ;

        // Step 1: Enable MOSC and set crystal value
        moscEnable();
        if (!waitMoscReady()) return CLOCK_ERR_MOSC_TIMEOUT;

        // Step 2: Configure RCC2 - bypass on, PLL powered up, DIV400 mode
        //         SYSDIV2 uses bits 28:22 with DIV400, divides by (SYSDIV2 + 1)
        SYSCTL_RCC2_R = RCC2_USERCC2
                      | RCC2_BYPASS2
                      | RCC2_DIV400
                      | ((divisor - 1) << RCC2_SYSDIV2_S)
                      | (OSCSRC_MOSC << RCC2_OSCSRC2_S);

        // Step 3: Enable system divider in RCC
        SYSCTL_RCC_R |= SYSCTL_RCC_USESYSDIV;

        // Step 4: Wait for PLL to lock
        if (!waitPllLock()) return CLOCK_ERR_PLL_TIMEOUT;

        // Step 5: Switch from oscillator to PLL by clearing bypass
        SYSCTL_RCC2_R &= ~RCC2_BYPASS2;

        currentFreq = freqHz;
        return CLOCK_OK;
    }

    return CLOCK_INVALID_FREQ;
}

uint32_t clockGetFreq(void) {
    return currentFreq;
}

void clockSetPWMDiv(ClockPwmDiv div) {
    if (div == PWM_DIV_NONE) {
        // Disable PWM divider - PWM runs at full SysClk
        SYSCTL_RCC_R &= ~RCC_USEPWMDIV;
    } else {
        // Clear divider field, set new value, enable PWM divider
        SYSCTL_RCC_R = (SYSCTL_RCC_R & ~RCC_PWMDIV_M)
                     | ((uint32_t)div << RCC_PWMDIV_S)
                     | RCC_USEPWMDIV;
    }
}

void clockEnableMoscMonitor(void) {
    // Enable clock validation. On MOSC failure, hardware switches to PIOSC
    // and fires the SYSCTL interrupt (IRQ 28). MOSCIM = 1 selects interrupt
    // over system reset. NOXTAL must be clear (crystal is present).
    MOSCCTL = (MOSCCTL & ~MOSCCTL_NOXTAL)
            | MOSCCTL_CVAL
            | MOSCCTL_MOSCIM;
}

void clockDisableMoscMonitor(void) {
    // Disable clock validation — default reset state
    MOSCCTL &= ~(MOSCCTL_CVAL | MOSCCTL_MOSCIM);
}