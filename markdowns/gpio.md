# GPIO Driver for TM4C123GH6PM

A lightweight GPIO hardware abstraction layer for the TM4C123GH6PM (Tiva C LaunchPad). Designed as a cleaner alternative to TI's TivaWare DriverLib for projects that target this specific chip.

## Why This Exists

Configuring GPIO on the TM4C123 with raw registers looks like this:

```c
SYSCTL_RCGCGPIO_R |= 0x00000020;   // enable clock for Port F (bit 5)
GPIO_PORTF_LOCK_R = 0x4C4F434B;    // write unlock key to LOCK register
GPIO_PORTF_CR_R = 0x01;            // allow changes to PF0 (NMI-locked pin)
GPIO_PORTF_DIR_R = 0x0E;           // PF1-PF3 output (bits 1-3), PF0+PF4 input (Port F only has pins 0-4)
GPIO_PORTF_PUR_R = 0x11;           // pull-ups on PF0 and PF4 (bits 0 and 4)
GPIO_PORTF_DEN_R = 0x1F;           // digital enable PF0-PF4 -- last step after all config
GPIO_PORTF_LOCK_R = 0;             // re-lock Port F
```

Seven lines of magic numbers, port-specific register names, and an unlock sequence you have to memorize. Repeat this for every port. If you forget the clock, the unlock, or the digital enable, the pin silently does nothing.

With this driver:

```c
gpioUnlock(PORT_F, PIN0);

GpioConfig leds = { .port = PORT_F, .pins = PIN1 | PIN2 | PIN3, .dir = OUTPUT };
GpioConfig sw   = { .port = PORT_F, .pins = PIN0 | PIN4, .pull = PULL_UP };

GpioConfig cfgs[] = { leds, sw };
gpioInitAll(cfgs, ARR_SIZE(cfgs));
```

Clock enabled automatically. Locked pins (PF0, PD7) auto-unlocked during init. Every electrical property visible in one struct. Works on any port without rewriting anything.

## Features

- **Config struct initialization** -- one struct describes the full electrical configuration of a pin group. Unspecified members default to safe values (input, 2mA, no pull, digital, GPIO mode).
- **Hardware address masking** -- `gpioWrite` and `gpioRead` compile to a single register access. No read-modify-write on the data register.
- **Bit-band support** -- atomic single-bit read/write without RMW races. Useful in ISRs.
- **Auto-unlock** -- PD7 and PF0 are automatically unlocked during `gpioInit`. Manual relock is available when needed.
- **JTAG protection** -- `gpioInit` blocks configuration of PC3:0 unless explicitly unlocked by the user first.
- **Full register coverage** -- direction, drive strength (2/4/8mA), slew rate, pull-up/down, open drain, alternate functions with PCTL encoding, analog mode, interrupt configuration, ADC trigger, uDMA trigger.
- **Interrupt safety** -- interrupt mask and pending flags are cleared before reconfiguring sense registers, preventing spurious interrupts during init.
- **Sleep-safe clock management** -- port readiness is verified via hardware register (`PRGPIO`), not cached state.

## Files

| File | Purpose |
|------|---------|
| `gpio.h` | Public API, config types, register offsets, inline helpers |
| `gpio.c` | Implementation -- all private state and register access |

## Dependencies

- `tm4c123gh6pm.h` (TI's register definition header)
- C99 compiler (for designated initializers)

## GpioConfig Members

All unspecified members zero-initialize to safe defaults via C99 designated initializers.

| Member | Type | Default | Description |
|--------|------|---------|-------------|
| `port` | `uint8_t` | `PORT_A` (0) | Port index: `PORT_A` through `PORT_F` |
| `pins` | `uint8_t` | 0 (throws ERR) | Bitmask: `PIN0`-`PIN7`, combine with `\|`, or `ALL_PINS` |
| `dir` | `GpioDir` | `INPUT` | `INPUT` or `OUTPUT` |
| `drive` | `GpioDrive` | `DRIVE_2` | `DRIVE_2`, `DRIVE_4`, or `DRIVE_8` (milliamps) |
| `pull` | `GpioPull` | `PULL_NONE` | `PULL_NONE`, `PULL_UP`, or `PULL_DOWN` |
| `intType` | `GpioIntType` | `INT_NONE` | `INT_NONE`, `RISING_EDGE`, `FALLING_EDGE`, `BOTH_EDGE`, `LOW_LEVEL`, `HIGH_LEVEL` |
| `mode` | `GpioMode` | `DIGITAL` | `DIGITAL` or `ANALOG` |
| `alt` | `uint8_t` | 0 (GPIO) | Alternate function: 0 = GPIO, 1-15 = PCTL encoding (Table 23-5) |
| `openDrain` | `bool` | Disabled | Open-drain output (ODR) |
| `slew` | `bool` | Disabled | Slew rate control (only effective with `DRIVE_8`) |
| `adc` | `bool` | Disabled | Pin triggers ADC sampling (ADCCTL) |
| `dma` | `bool` | Disabled | Pin triggers uDMA transfer (DMACTL) |

## Quick Start

### Basic LED and Button

```c
#include "gpio.h"

int main(void) {
    // LED on PF1 (red), PF2 (blue), PF3 (green)
    gpioInit((GpioConfig){
        .port  = PORT_F,
        .pins  = PIN1 | PIN2 | PIN3,
        .dir   = OUTPUT
    });

    // Buttons on PF0 (SW2) and PF4 (SW1), active-low with pull-ups
    // PF0 is NMI-locked at reset -- gpioInit handles the unlock
    gpioInit((GpioConfig){
        .port  = PORT_F,
        .pins  = PIN0 | PIN4,
        .dir   = INPUT,
        .pull  = PULL_UP
    });

    // Turn on red LED
    gpioSet(PORT_F, PIN1);

    // Read SW1
    if (gpioRead(PORT_F, PIN4) == LOW) {
        gpioToggle(PORT_F, PIN2);   // toggle blue
    }

    // Turn off all LEDs
    gpioClear(PORT_F, PIN1 | PIN2 | PIN3);
}
```

**Same thing with raw registers:**

```c
#include "tm4c123gh6pm.h"

int main(void) {
    SYSCTL_RCGCGPIO_R |= 0x20;                     // enable clock for Port F (bit 5)
    while (!(SYSCTL_PRGPIO_R & 0x20)) {}            // wait until Port F peripheral is ready

    GPIO_PORTF_LOCK_R = 0x4C4F434B;                 // unlock Port F commit register
    GPIO_PORTF_CR_R |= 0x01;                        // allow config changes on PF0

    GPIO_PORTF_DIR_R = 0x0E;                        // PF1-PF3 output (bits 1-3), PF0+PF4 input (Port F only has pins 0-4)
    GPIO_PORTF_PUR_R = 0x11;                        // pull-ups on PF0 and PF4 (bits 0 and 4)
    GPIO_PORTF_DEN_R = 0x1F;                        // digital enable PF0-PF4 -- last step after all config

    GPIO_PORTF_DATA_R |= 0x02;                      // turn on red LED (PF1) -- read-modify-write

    if (!(GPIO_PORTF_DATA_R & 0x10)) {              // read SW1 (PF4), active-low
        GPIO_PORTF_DATA_R ^= 0x04;                  // toggle blue LED (PF2) -- read-modify-write
    }

    GPIO_PORTF_DATA_R &= ~0x0E;                     // turn off PF1-PF3 -- read-modify-write
}
```

The raw version uses magic numbers (`0x20`, `0x0E`, `0x1F`, `0x11`, `0x4C4F434B`), port-specific register names that must be rewritten for every port, and read-modify-write on the data register. The driver version is port-agnostic, self-documenting, and the data operations are atomic via hardware address masking.

**Same thing with TivaWare DriverLib:**

```c
#include <stdint.h>
#include <stdbool.h>
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"

int main(void) {
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);    // enable clock for Port F
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF)) {}  // wait until ready

    // Unlock PF0 -- TivaWare has no unlock API, must use raw registers
    HWREG(GPIO_PORTF_BASE + GPIO_O_LOCK) = GPIO_LOCK_KEY;
    HWREG(GPIO_PORTF_BASE + GPIO_O_CR) |= 0x01;

    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3);
    GPIOPinTypeGPIOInput(GPIO_PORTF_BASE, GPIO_PIN_0 | GPIO_PIN_4);
    GPIOPadConfigSet(GPIO_PORTF_BASE, GPIO_PIN_0 | GPIO_PIN_4,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_1, GPIO_PIN_1);  // red on

    if (GPIOPinRead(GPIO_PORTF_BASE, GPIO_PIN_4) == 0) {
        // TivaWare has no toggle -- must read, XOR, write manually
        uint8_t val = GPIOPinRead(GPIO_PORTF_BASE, GPIO_PIN_2);
        GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_2, val ^ GPIO_PIN_2);
    }

    GPIOPinWrite(GPIO_PORTF_BASE,
                 GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3, 0);  // LEDs off
}
```

TivaWare gives you named constants and functions but still requires raw register access for pin unlocking (it has no unlock API), splits pin configuration across multiple calls (`GPIOPinTypeGPIOOutput`, `GPIOPinTypeGPIOInput`, `GPIOPadConfigSet`), and provides no toggle function. The function names are also verbose -- `GPIOPadConfigSet` with its four parameters is not obvious at a glance. This driver consolidates everything into a single config struct and handles unlocking automatically.

### Interrupts with Buttons

```c
#include "gpio.h"

#define SW_PINS  (PIN0 | PIN4)

int main(void) {
    GpioConfig buttons = {
        .port    = PORT_F,
        .pins    = SW_PINS,
        .dir     = INPUT,
        .pull    = PULL_UP,
        .intType = FALLING_EDGE
    };
    gpioInit(buttons);

    // Enable GPIO interrupt after init
    gpioClearInterrupt(PORT_F, SW_PINS);
    gpioEnableInterrupt(PORT_F, SW_PINS);

    // Enable IRQ 30 (Port F) in NVIC -- not part of GPIO driver
    NVIC_EN0_R |= (1 << 30);

    while (1) {}
}

// Port F ISR
void GPIOFHandler(void) {
    uint8_t status = gpioIntStatusRead(PORT_F);

    if (status & PIN4) {
        gpioToggle(PORT_F, PIN1);           // SW1 -> toggle red
    }
    if (status & PIN0) {
        gpioToggle(PORT_F, PIN2);           // SW2 -> toggle blue
    }

    gpioClearInterrupt(PORT_F, status);     // clear what fired
}
```

**Same thing with raw registers:**

```c
#include "tm4c123gh6pm.h"

int main(void) {
    SYSCTL_RCGCGPIO_R |= 0x20;                     // enable clock for Port F
    while (!(SYSCTL_PRGPIO_R & 0x20)) {}            // wait until ready

    GPIO_PORTF_LOCK_R = 0x4C4F434B;                 // unlock commit register
    GPIO_PORTF_CR_R |= 0x01;                        // allow config on PF0
    GPIO_PORTF_DIR_R &= ~0x11;                      // PF0 and PF4 as input (bits 0 and 4)
    GPIO_PORTF_PUR_R |= 0x11;                       // pull-ups on PF0 and PF4
    GPIO_PORTF_DEN_R |= 0x1F;                       // digital enable PF0-PF4 -- last step after all config

    // Interrupt configuration
    GPIO_PORTF_IM_R  &= ~0x11;                      // mask PF0+PF4 during config
    GPIO_PORTF_IS_R  &= ~0x11;                      // edge-sensitive (not level)
    GPIO_PORTF_IBE_R &= ~0x11;                      // single edge (not both)
    GPIO_PORTF_IEV_R &= ~0x11;                      // falling edge (active-low buttons)
    GPIO_PORTF_ICR_R  =  0x11;                      // clear any pending interrupts
    GPIO_PORTF_IM_R  |=  0x11;                       // unmask PF0 and PF4

    NVIC_EN0_R |= (1 << 30);                        // enable IRQ 30 (Port F) in NVIC

    while (1) {}
}

void GPIOFHandler(void) {
    if (GPIO_PORTF_MIS_R & 0x10) {                  // check if PF4 (SW1) triggered
        GPIO_PORTF_DATA_R ^= 0x02;                  // toggle red LED (PF1) -- RMW
        GPIO_PORTF_ICR_R = 0x10;                    // clear PF4 interrupt
    }
    if (GPIO_PORTF_MIS_R & 0x01) {                  // check if PF0 (SW2) triggered
        GPIO_PORTF_DATA_R ^= 0x04;                  // toggle blue LED (PF2) -- RMW
        GPIO_PORTF_ICR_R = 0x01;                    // clear PF0 interrupt
    }
}
```

### Bit-Band Atomic Access

```c
#include "gpio.h"

// Cache bit-band pointers at file scope
vuint32 *red, *blue, *sw1;

int main(void) {
    GpioConfig leds = { .port = PORT_F, .pins = PIN1 | PIN2, .dir = OUTPUT };
    GpioConfig btn  = { .port = PORT_F, .pins = PIN4, .pull = PULL_UP };
    gpioInit(leds);
    gpioInit(btn);

    // Resolve once, use forever -- each access is a single STR/LDR
    red = gpioBitBandAddr(PORT_F, PIN1);
    blue = gpioBitBandAddr(PORT_F, PIN2);
    sw1 = gpioBitBandAddr(PORT_F, PIN4);

    *red = 1;                   // atomic set, no read-modify-write
    *blue = 0;                  // atomic clear

    if (*sw1 == 0) {            // atomic read
        *red = 0;
        *blue = 1;
    }
}
```

Bit-band access is only available on APB (the default bus). Each pointer dereference compiles to a single ARM store or load instruction -- no function call, no RMW race. This is particularly valuable inside ISRs where atomicity matters and cycle count is tight.

There is no raw register or TivaWare equivalent. TivaWare does not expose bit-banding at all. The raw register equivalent would be manual bit-band address calculation:

```c
// Manual bit-band for PF1 data register
// Base: 0x40025000, DATA offset: 0x3FC, bit 1
// Alias = 0x42000000 + ((0x400253FC - 0x40000000) << 5) + (1 << 2)
#define RED_BB  (*((volatile uint32_t *)0x424A7F04))
RED_BB = 1;
```

Functional, but the address is hand-calculated and impossible to read. One wrong nibble and you're writing to the wrong peripheral.

## API Summary

### Init

| Function | Description |
|----------|-------------|
| `gpioInit(cfg)` | Configure pin(s) from a GpioConfig struct |
| `gpioInitAll(cfgs, count)` | Batch-init from an array of configs |
| `gpioSetBus(port, bus)` | Select APB or AHB (call before init) |

### Data

| Function | Description |
|----------|-------------|
| `gpioWrite(port, mask, value)` | Write to pin(s), value must be bit-aligned |
| `gpioRead(port, mask)` | Read pin(s), returned masked |
| `gpioToggle(port, mask)` | XOR toggle pin(s) |
| `gpioSet(port, pins)` | Drive pin(s) high (inline) |
| `gpioClear(port, pins)` | Drive pin(s) low (inline) |
| `gpioWriteBus(port, mask, value)` | Write right-aligned value to pin group |
| `gpioReadBus(port, mask)` | Read pin group, returned right-aligned |

### Bit-Band

| Function | Description |
|----------|-------------|
| `gpioBitBandAddr(port, pin)` | Get atomic alias pointer (APB only, single pin) |

### Interrupts

| Function | Description |
|----------|-------------|
| `gpioEnableInterrupt(port, pins)` | Unmask interrupt |
| `gpioDisableInterrupt(port, pins)` | Mask interrupt |
| `gpioClearInterrupt(port, pins)` | Clear pending (call in ISR) |
| `gpioIntStatusRead(port)` | Read masked interrupt status |

### Lock / Unlock

| Function | Description |
|----------|-------------|
| `gpioUnlock(port, pins)` | Unlock protected pins for configuration |
| `gpioLock(port, pins)` | Re-lock pins (manual, not automatic) |

### Runtime Reconfiguration

| Function | Description |
|----------|-------------|
| `gpioSetDir(port, pins, dir)` | Change direction |
| `gpioSetDrive(port, pins, drive, slew)` | Change drive strength |
| `gpioSetPull(port, pins, pull)` | Change pull resistor |
| `gpioSetAlt(port, pins, alt)` | Change alternate function |
| `gpioSetODrain(port, pins, drain)` | Change open drain |
| `gpioSetInterrupt(port, pins, intType)` | Change interrupt sense |
| `gpioSetADCTrigger(port, pins, adc)` | Enable/disable ADC trigger |
| `gpioSetDMATrigger(port, pins, dma)` | Enable/disable uDMA trigger |
| `gpioSetMode(port, pins, mode)` | Change digital/analog mode |

## Design Decisions

**Manual relock.** `gpioInit` auto-unlocks PD7/PF0 but does not relock. This is intentional -- auto-relocking would silently break subsequent `gpioSetPull` or `gpioSetDir` calls on those pins. The user calls `gpioLock` when they are done configuring.

**JTAG protection via CR.** PC3:0 are JTAG/SWD pins. `gpioInit` reads the commit register to determine if the user explicitly unlocked them. If not, it returns `GPIO_ERR_JTAG`. No shadow variable -- the hardware register is the source of truth.

**No config read-back.** The driver does not provide getters for direction, drive, pull, etc. The hardware registers are the source of truth and can be read directly if needed. The typical use case is configure-once at startup, not runtime introspection.

**Static internals.** Base address arrays, bus selection state, and all `_base` helper functions are `static` in `gpio.c`. Nothing leaks into the header. Users see only the public API.

**All data operations compile to a single register access at -O1 or higher.** The `portBase` lookup is a small static function that the compiler inlines. No overhead worth measuring.

## Protected Pins

| Pin | Function at Reset | Behavior |
|-----|-------------------|----------|
| PF0 | NMI | Auto-unlocked by `gpioInit` |
| PD7 | NMI | Auto-unlocked by `gpioInit` |
| PC3:0 | JTAG/SWD | Blocked unless user calls `gpioUnlock` first |

If you override PC3:0 and flash that code, the debugger loses access on the next reset. Add `GPIO_JTAG_SAFE_DELAY()` at the top of `main()` to give the debugger a halt window before your init runs. Recovery is always possible via the ROM bootloader over UART.

## Build

Add `gpio.c` and `gpio.h` to your project alongside `tm4c123gh6pm.h`. No external dependencies. Compile with `-std=c99` or later. Recommended optimization: `-O2 -flto`.

## Target

TM4C123GH6PM only. This is not a portable HAL -- it is a purpose-built driver for one chip, optimized for that chip's register layout, address masking behavior, and bit-band region.

## License

MIT