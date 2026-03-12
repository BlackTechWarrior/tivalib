# Tivalib - A TM4C123 HAL

A minimal, expressive hardware abstraction layer for the **TM4C123GH6PM** (ARM Cortex-M4F) microcontroller, built from the ground up using direct register access.

Designed for clarity and safety — config structs over magic numbers, descriptive error enums over silent failures, and consistent API patterns across every module.

## Modules

| Module   | Status | Description                                      |
|----------|--------|--------------------------------------------------|
| Clock    | ✅     | PLL configuration, oscillator selection, clock gating |
| GPIO     | ✅     | Digital/analog I/O, interrupts, JTAG protection  |
| SysTick  | ✅     | System timer with millisecond helpers             |
| NVIC     | ✅     | Interrupt enable, priority, and pending control   |
| UART     | 🔧     | In progress                                       |
| ADC      | 📋     | Planned                                           |
| I2C      | 📋     | Planned                                           |
| SPI      | 📋     | Planned                                           |
| PWM      | 📋     | Planned                                           |
| Timer    | 📋     | Planned                                           |
| DMA      | 📋     | Planned — µDMA transfers for UART, SPI, ADC       |
| Power    | 📋     | Planned — Sleep, deep sleep, and hibernation modes |

## Quick Example

```c
#include "tivalib.h" //includes all the header files

int main(void) {
    clockInit(MHZ(80));

    GpioConfig led = {
        .port = PORT_F,
        .pins = PIN1 | PIN2 | PIN3,
        .dir  = OUTPUT,
        .mode = DIGITAL,
    };
    gpioInit(&led);

    systickEnable(MS(500), SYSTICK_SYSCLK);

    while (1) {}
}

void SysTick_Handler(void) {
    gpioToggle(PORT_F, PIN2);
}
```

## Building

Targets the TM4C123GH6PM on the EK-TM4C123GXL (Tiva C LaunchPad). Built and tested with ARM GCC (`arm-none-eabi-gcc`).

## License

MIT
