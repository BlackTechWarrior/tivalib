/**
 * gpio.h - GPIO Driver API for TM4C123GH6PM
 *
 * Unified API: all operations take a port and pin mask.
 * For port-wide operations, use ALL_PINS (0xFF) as the mask.
 *
 * Author: Pete
 */

#ifndef GPIO_H
#define GPIO_H

#include "tm4c123gh6pm.h"
#include "types.h"

// === Utility Macros =========================================================

/** Returns element count of a statically allocated array. Not for pointers. */
#define ARR_SIZE(arr)           (sizeof(arr) / sizeof((arr)[0]))

/**
 * Builds a contiguous bitmask from pin `start` to pin `end` (inclusive).
 *   PIN_RANGE(0, 3)  -> 0x0F  (pins 0-3)
 *   PIN_RANGE(4, 7)  -> 0xF0  (pins 4-7)
 *   PIN_RANGE(1, 3)  -> 0x0E  (pins 1-3)
 */
#define PIN_RANGE(start, end)   (((1 << ((end) - (start) + 1)) - 1) << (start))


// === Pin Masks ==============================================================
// Single-pin masks. Combine with | for multi-pin operations.
//   PIN1 | PIN2 | PIN3      -> pins 1-3
//   PIN_RANGE(1, 3)         -> same thing
//   ALL_PINS                -> entire port

#define PIN0        (1 << 0)
#define PIN1        (1 << 1)
#define PIN2        (1 << 2)
#define PIN3        (1 << 3)
#define PIN4        (1 << 4)
#define PIN5        (1 << 5)
#define PIN6        (1 << 6)
#define PIN7        (1 << 7)
#define ALL_PINS    0xFF        // Port-wide mask for read/write/toggle/init

// === Port Identifiers =======================================================
// Index into the base address LUT. Matches the bit position in RCGCGPIO.

#define PORT_A      0
#define PORT_B      1
#define PORT_C      2           // PC3:0 are JTAG — gpioInit blocks these
#define PORT_D      3           // PD7 is NMI — auto-unlocked by gpioInit
#define PORT_E      4
#define PORT_F      5           // PF0 is NMI — auto-unlocked by gpioInit

// === Logic Levels ===========================================================

/** Drive all targeted pins low.
 *   gpioWrite(PORT_F, PIN1 | PIN2, LOW);   */
#define LOW         0x00

/** Drive specific pins high within a mask. Reads naturally in gpioWrite calls.
 *   gpioWrite(PORT_F, PIN1 | PIN2 | PIN3, HIGH(PIN1));  // only PIN1 high  */
#define HIGH(pins)  (pins)

/** Drive an entire port high.
 *   gpioWrite(PORT_F, ALL_PINS, HIGH_PORT);  */
#define HIGH_PORT   0xFF

// === Register Offsets =======================================================
// Byte offsets from a port's base address. Identical across all six ports —
// only the base address changes (APB vs AHB). Used internally by the driver;
// exposed here for advanced direct-register access if needed.

// Data & direction
#define DATA_OFFSET     0x3FC   // Full-port data (mask = 0xFF via addr bits)
#define DIR_OFFSET      0x400   // 1 = output, 0 = input per bit

// Alternate function
#define AFSEL_OFFSET    0x420   // 1 = alternate fn, 0 = GPIO per bit
#define PCTL_OFFSET     0x52C   // 4-bit mux field per pin (Table 23-5)

// Drive strength & output type
#define DR2R_OFFSET     0x500   // 2mA drive select
#define DR4R_OFFSET     0x504   // 4mA drive select
#define DR8R_OFFSET     0x508   // 8mA drive select
#define SLR_OFFSET      0x518   // Slew rate limit (8mA only)
#define ODR_OFFSET      0x50C   // Open drain enable

// Pull resistors
#define PUR_OFFSET      0x510   // Pull-up enable
#define PDR_OFFSET      0x514   // Pull-down enable

// Digital / analog mode
#define DEN_OFFSET      0x51C   // Digital enable
#define AMSEL_OFFSET    0x528   // Analog mode select

// Lock / commit (for protected pins: PD7, PF0)
#define LOCK_OFFSET     0x520   // Write LOCK_KEY to unlock
#define CR_OFFSET       0x524   // Commit register — gates writes to protected regs

// Interrupts
#define IS_OFFSET       0x404   // 1 = level-sensitive, 0 = edge-sensitive
#define IBE_OFFSET      0x408   // 1 = both edges trigger
#define IEV_OFFSET      0x40C   // 1 = rising/high, 0 = falling/low
#define IM_OFFSET       0x410   // Interrupt mask (1 = enabled)
#define RIS_OFFSET      0x414   // Raw interrupt status (pre-mask)
#define MIS_OFFSET      0x418   // Masked interrupt status (post-mask)
#define ICR_OFFSET      0x41C   // Write 1 to clear corresponding interrupt

// Peripheral triggers
#define ADCCTL_OFFSET   0x530   // GPIO pin triggers ADC sampling
#define DMACTL_OFFSET   0x534   // GPIO pin triggers uDMA transfer

// === Constants ==============================================================

#define LOCK_KEY        0x4C4F434B  // "LOCL" — unlocks the CR register
#define PORT_COUNT      6           // Ports A-F on TM4C123
#define LOCKED_PINS_D   PIN7        // PD7 — NMI, locked at reset
#define LOCKED_PINS_F   PIN0        // PF0 — NMI, locked at reset

/** Call at top of main() before any clock or GPIO init when using JTAG
 *  pins (PC3:0) as GPIO. Gives the debugger a buffer at the default 16MHz
 *  reset clock to halt the core before JTAG is overridden. 
 *  Using this delay isn't the professional way to do it and should be used
 *  with caution.
 */
#define GPIO_JTAG_SAFE_DELAY()  do { \
                                    volatile uint32_t _i; \
                                    for (_i = 0; _i < 2000000; _i++) {} \
                                } while(0)

// === IRQ Numbers ===============================================================
// For use with NVIC functions. Matches the IRQ number in the datasheet (Table 2-1).
#define IRQ_PORTA      0    // Port A interrupt
#define IRQ_PORTB      1    
#define IRQ_PORTC      2
#define IRQ_PORTD      3
#define IRQ_PORTE      4
#define IRQ_PORTF      30

// === Config Enums ===========================================================

/** Return statuses for select GPIO functions. Check to diagnose config failures. */
typedef enum {
    GPIO_OK = 0,        // Configuration succeeded
    GPIO_ERR_INVL_PORT, // Port index >= PORT_COUNT
    GPIO_ERR_INVL_PINS, // No pins provided 
    GPIO_ERR_INVL_ALT,  // Alt value greater than 15
    GPIO_ERR_JTAG       // Attempted PC3:0 (reserved for JTAG/SWD)
} GpioStatus;

typedef enum {
    INPUT = 0,          // DIR bit = 0
    OUTPUT              // DIR bit = 1
} GpioDir;

/** Drive strength in milliamps. Slew rate control only applies to DRIVE_8. */
typedef enum {
    DRIVE_2 = 0,        // 2mA (default after reset)
    DRIVE_4,            // 4mA
    DRIVE_8             // 8mA — enables slew rate option
} GpioDrive;

typedef enum {
    PULL_NONE = 0,      // No pull resistor (floating)
    PULL_UP,            // Internal pull-up enabled
    PULL_DOWN           // Internal pull-down enabled
} GpioPull;

/** Interrupt sense configuration. Set type here, then call
 *  gpioEnableInterrupt() separately to unmask. */
typedef enum {
    INT_NONE = 0,       // No interrupt — clears IS/IBE/IEV bits
    RISING_EDGE,        // Edge-sensitive, IEV = 1
    FALLING_EDGE,       // Edge-sensitive, IEV = 0
    BOTH_EDGE,          // Edge-sensitive, IBE = 1 (IEV ignored)
    LOW_LEVEL,          // Level-sensitive, IEV = 0
    HIGH_LEVEL          // Level-sensitive, IEV = 1
} GpioIntType;

typedef enum {
    DIGITAL = 0,        // DEN = 1, AMSEL = 0
    ANALOG              // DEN = 0, AMSEL = 1 (for ADC/comparator input)
} GpioMode;

/** Bus selection. Call gpioSetBus() BEFORE gpioInit() if using AHB. */
typedef enum {
    APB = 0,            // Advanced Peripheral Bus (default, supports bit-banding)
    AHB                 // Advanced High-performance Bus (no bit-banding)
} GpioBus;

// === Bus Configuration =====================================================

/**
 * Select APB or AHB bus for a port. Must be called before gpioInit().
 * AHB is faster but loses bit-band access. APB is the default.
 *   gpioSetBus(PORT_F, AHB);
 */
void gpioSetBus(uint8_t port, GpioBus bus);

// === Pin Configuration Struct ===============================================

/**
 * GPIO configuration struct. Uses C99 designated initializers -
 * unspecified members zero-initialize to safe defaults:
 *   dir=INPUT, drive=DRIVE_2, pull=PULL_NONE, mode=DIGITAL,
 *   alt=0(GPIO), intType=INT_NONE, openDrain/slew/adc/dma=false
 *
 * Minimal input pin:
 *   (GpioConfig){ .port = PORT_F, .pins = PIN4, .dir = INPUT, .pull = PULL_UP }
 *
 * Output with 8mA + slew:
 *   (GpioConfig){ .port = PORT_B, .pins = PIN0, .dir = OUTPUT,
 *                 .drive = DRIVE_8, .slew = true }
 *
 * UART alternate function (U0Rx/U0Tx on PA0/PA1, PCTL = 1):
 *   (GpioConfig){ .port = PORT_A, .pins = PIN0 | PIN1, .alt = 1 }
 *
 * ADC analog input:
 *   (GpioConfig){ .port = PORT_E, .pins = PIN3, .mode = ANALOG }
 */
typedef struct {
    uint8_t     port;       // PORT_A through PORT_F (0-5)
    uint8_t     pins;       // Bitmask: PIN0-PIN7, combined with |, or ALL_PINS
    uint8_t     alt;        // 0 = GPIO, 1-15 = alternate function (Table 23-5)
    bool        openDrain;  // true = open-drain output (ODR)
    bool        slew;       // true = slew rate control (only effective with DRIVE_8)
    bool        adc;        // true = pin triggers ADC (ADCCTL)
    bool        dma;        // true = pin triggers uDMA (DMACTL)
    GpioDir     dir;        // INPUT or OUTPUT
    GpioDrive   drive;      // DRIVE_2, DRIVE_4, or DRIVE_8
    GpioPull    pull;       // PULL_NONE, PULL_UP, or PULL_DOWN
    GpioIntType intType;    // Interrupt type (still needs gpioEnableInterrupt)
    GpioMode    mode;       // DIGITAL or ANALOG
} GpioConfig;

// === Initialization =========================================================

/**
 * Initialize pin(s) from a config struct. Enables port clock, handles
 * auto-unlock for PD7/PF0 (requires manual relock after), and returns a status.
 *   GpioStatus s = gpioInit(myCfg);
 *   if (s == GPIO_ERR_JTAG) { ... }
 */
GpioStatus gpioInit(GpioConfig *cfg);

/**
 * Batch-initialize from an array of configs.
 *   GpioConfig cfgs[] = { ledCfg, btnCfg, uartCfg };
 *   gpioInitAll(cfgs, ARR_SIZE(cfgs));
 */
GpioStatus gpioInitAll(GpioConfig *cfgs, uint8_t count);

// === Data Operations ========================================================
// All functions use hardware address masking - only bits in `mask` are touched.

/**
 * Write value to pin(s). Unmasked bits are unaffected.
 *   gpioWrite(PORT_F, PIN1, HIGH(PIN1));       // one pin high
 *   gpioWrite(PORT_F, PIN1 | PIN2, LOW);       // two pins low
 *   gpioWrite(PORT_F, ALL_PINS, 0x0E);         // port-wide pattern
 */
void gpioWrite(uint8_t port, uint8_t mask, uint8_t value);

/**
 * Read pin(s). Returned value is masked to requested pins.
 *   uint8_t sw1 = gpioRead(PORT_F, PIN4);          // single pin
 *   uint8_t nibble = gpioRead(PORT_B, PIN_RANGE(0, 3)); // contiguous range
 *   if (gpioRead(PORT_F, PIN4) == LOW) { ... }      // button pressed
 */
uint8_t gpioRead(uint8_t port, uint8_t mask);

/**
 * Toggle pin(s). XORs current state of masked pins.
 *   gpioToggle(PORT_F, PIN2);                   // blink one LED
 *   gpioToggle(PORT_F, PIN1 | PIN2 | PIN3);     // toggle all LEDs
 */
void gpioToggle(uint8_t port, uint8_t mask);

/**
 * Write a right-aligned value to a contiguous pin group.
 * Value is shifted to align with the lowest bit in mask.
 *   gpioWriteBus(PORT_B, PIN_RANGE(4, 7), 0x09);  // writes 0x90 to port
 */
void gpioWriteBus(uint8_t port, uint8_t mask, uint8_t value);

/**
 * Read a contiguous pin group, returned right-aligned.
 *   uint8_t val = gpioReadBus(PORT_B, PIN_RANGE(4, 7));  // 0-15
 */
uint8_t gpioReadBus(uint8_t port, uint8_t mask);

// === Inline Convenience =====================================================
// Zero-cost wrappers - compile to the same masked store as gpioWrite.

/** Drive pin(s) high.  gpioSet(PORT_F, PIN1 | PIN3); */
static inline void gpioSet(uint8_t port, uint8_t pins) {
    gpioWrite(port, pins, HIGH(pins));
}

/** Drive pin(s) low.  gpioClear(PORT_F, PIN1 | PIN3); */
static inline void gpioClear(uint8_t port, uint8_t pins) {
    gpioWrite(port, pins, LOW);
}

// === Bit-Band Access ========================================================

/**
 * Returns a pointer to the bit-band alias for a single pin's DATA bit.
 * Enables atomic read/write without read-modify-write. APB only.
 * Returns NULL if pin is multi-bit, zero, or port uses AHB.
 *
 *   vuint32 *red = gpioBitBandAddr(PORT_F, PIN1);
 *   *red = 1;         // set high (atomic, no RMW)
 *   *red = 0;         // set low
 *   if (*red) { ... } // read
 *
 * Or as a macro for register-like syntax:
 *   #define RED_LED  (*gpioBitBandAddr(PORT_F, PIN1))
 *   RED_LED = 1;
 */
vuint32 *gpioBitBandAddr(uint8_t port, uint8_t pin);

// === Interrupt Functions ====================================================
// Config flow: gpioInit (sets type) -> gpioClearInterrupt -> gpioEnableInterrupt
// ISR flow:    gpioIntStatusRead -> handle -> gpioClearInterrupt

/**
 * Unmask interrupt for pin(s). Sets IM register bits.
 *   gpioEnableInterrupt(PORT_F, PIN0 | PIN4);
 */
void gpioEnableInterrupt(uint8_t port, uint8_t pins);

/**
 * Mask interrupt for pin(s). Clears IM register bits.
 *   gpioDisableInterrupt(PORT_F, PIN0 | PIN4);
 */
void gpioDisableInterrupt(uint8_t port, uint8_t pins);

/**
 * Clear pending interrupt for pin(s). Write 1 to ICR.
 * Must be called inside the ISR to prevent re-entry.
 *   gpioClearInterrupt(PORT_F, PIN4);
 */
void gpioClearInterrupt(uint8_t port, uint8_t pins);

/**
 * Read the masked interrupt status (MIS) for a port.
 * Returns bitmask of pins with active, unmasked interrupts.
 *   if (gpioIntStatusRead(PORT_F) & PIN4) { // SW1 pressed }
 */
uint8_t gpioIntStatusRead(uint8_t port);

// === Lock / Unlock ==========================================================
// gpioInit auto-handles PD7/PF0. These are for manual control outside init.

/**
 * Unlock protected pin(s) for configuration.
 *   gpioUnlock(PORT_F, PIN0);   // unlock NMI pin for GPIO use
 */
void gpioUnlock(uint8_t port, uint8_t pins);

/**
 * Re-lock pin(s). CR becomes read-only, protecting the config.
 *   gpioLock(PORT_F, PIN0);
 */
void gpioLock(uint8_t port, uint8_t pins);

// === Runtime Reconfiguration ================================================
// Change individual settings after gpioInit without rebuilding the full config.

void gpioSetDir(uint8_t port, uint8_t pins, GpioDir dir);
void gpioSetDrive(uint8_t port, uint8_t pins, GpioDrive drive, bool slew);
void gpioSetPull(uint8_t port, uint8_t pins, GpioPull pull);
GpioStatus gpioSetAlt(uint8_t port, uint8_t pins, uint8_t alt);
void gpioSetODrain(uint8_t port, uint8_t pins, bool drain);
void gpioSetInterrupt(uint8_t port, uint8_t pins, GpioIntType intType);
void gpioSetADCTrigger(uint8_t port, uint8_t pins, bool adc);
void gpioSetDMATrigger(uint8_t port, uint8_t pins, bool dma);

#endif /* GPIO_H */
