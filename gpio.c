/**
 * gpio.c - GPIO Driver Implementation for TM4C123GH6PM
 *
 * Unified API: pin and port operations use the same functions.
 * Pass ALL_PINS as the mask for port-wide behavior.
 *
 * Author: Pete
 */

#include "gpio.h"
#include "clock.h"
#include <stddef.h>

// === Private Data ===========================================================

static const uint32_t AHB_BASES[PORT_COUNT] = {
    0x40058000, // PORT_A
    0x40059000, // PORT_B
    0x4005A000, // PORT_C
    0x4005B000, // PORT_D
    0x4005C000, // PORT_E
    0x4005D000  // PORT_F
};

static const uint32_t APB_BASES[PORT_COUNT] = {
    0x40004000, // PORT_A
    0x40005000, // PORT_B
    0x40006000, // PORT_C
    0x40007000, // PORT_D
    0x40024000, // PORT_E
    0x40025000  // PORT_F
};

static bool port_uses_ahb[PORT_COUNT] = {0};

// === Private Helpers ========================================================

static uint32_t portBase(uint8_t port) {
    if (port >= PORT_COUNT) return 0;
    return port_uses_ahb[port] ? AHB_BASES[port] : APB_BASES[port];
}

static uint8_t getStartBit(uint8_t mask) {
    if (mask == 0) return 0;
    uint8_t bit = 0;
    // We stay in this while loop until we find first set bit
    while (mask && !(mask & (1 << bit))) bit++;
    return bit;
}

static uint8_t getLockedPins(uint8_t port) {
    switch(port) {
        case PORT_D :   return LOCKED_PINS_D; 
        case PORT_F:    return LOCKED_PINS_F; 
        default:        return 0;
    }
}

// === Internal configuration ================================================
// === This allows us to just call port bases in gpioInit once ===============
static void setDir_base(uint32_t base, uint8_t pins, GpioDir dir) {
    if (dir == OUTPUT)
        *(vuint32 *)(base + DIR_OFFSET) |= pins;
    else
        *(vuint32 *)(base + DIR_OFFSET) &= ~pins;
}

static void setADC_base (uint32_t base, uint8_t pins, bool adc) {
    if (adc) *(vuint32 *)(base + ADCCTL_OFFSET) |= pins; 
    else *(vuint32 *)(base + ADCCTL_OFFSET) &= ~pins; 
}

static void setDMA_base (uint32_t base, uint8_t pins, bool dma) {
    if (dma) *(vuint32 *)(base + DMACTL_OFFSET) |= pins; 
    else *(vuint32 *)(base + DMACTL_OFFSET) &= ~pins;  
}

static void setDrive_base(uint32_t base, uint8_t pins, GpioDrive drive, bool slew) {

    *(vuint32 *)(base + DR2R_OFFSET) &= ~pins;
    *(vuint32 *)(base + DR4R_OFFSET) &= ~pins;
    *(vuint32 *)(base + DR8R_OFFSET) &= ~pins;
    *(vuint32 *)(base + SLR_OFFSET)  &= ~pins;

    uint32_t offset;
    switch (drive) {
        case DRIVE_4:   offset = DR4R_OFFSET; break;
        case DRIVE_8:   offset = DR8R_OFFSET; 
                        if (slew) *(vuint32 *)(base + SLR_OFFSET) |= pins; 
                        break;
        default:      offset = DR2R_OFFSET; break;
    }
    *(vuint32 *)(base + offset) |= pins;
}

static void setPull_base(uint32_t base, uint8_t pins, GpioPull pull) {
    *(vuint32 *)(base + PUR_OFFSET) &= ~pins;
    *(vuint32 *)(base + PDR_OFFSET) &= ~pins;

    if (pull == PULL_UP)
        *(vuint32 *)(base + PUR_OFFSET) |= pins;
    else if (pull == PULL_DOWN)
        *(vuint32 *)(base + PDR_OFFSET) |= pins;
}

static void setAlt_base(uint32_t base, uint8_t pins, uint8_t alt) {
    if (alt == 0) {
        *(vuint32 *)(base + AFSEL_OFFSET) &= ~pins;
    } 
    else {
        *(vuint32 *)(base + AFSEL_OFFSET) |= pins;

        uint32_t pctl_mask  = 0;
        uint32_t pctl_value = 0;

        uint8_t i;
        for (i = 0; i < 8; i++) {
            if (pins & (1 << i)) {
                pctl_mask  |= (0xF << (i << 2));
                pctl_value |= ((uint32_t)alt << (i << 2));
            }
        }

        uint32_t pctl = *(vuint32 *)(base + PCTL_OFFSET);
        pctl = (pctl & ~pctl_mask) | pctl_value;
        *(vuint32 *)(base + PCTL_OFFSET) = pctl;
    }
}

static void setODrain_base(uint32_t base, uint8_t pins, bool drain) {
    if (drain)
        *(vuint32 *)(base + ODR_OFFSET) |= pins;
    else
        *(vuint32 *)(base + ODR_OFFSET) &= ~pins;
}

static void setInterrupt_base(uint32_t base, uint8_t pins, GpioIntType intType) {
    *(vuint32 *)(base + IM_OFFSET)  &= ~pins;   // mask during config
    *(vuint32 *)(base + ICR_OFFSET)  = pins;     // clear any pending (write 1 to clear)
    vuint32 *IS_REG  = (vuint32 *)(base + IS_OFFSET);
    vuint32 *IBE_REG = (vuint32 *)(base + IBE_OFFSET);
    vuint32 *IEV_REG = (vuint32 *)(base + IEV_OFFSET);

    *IS_REG  &= ~pins;
    *IEV_REG &= ~pins;
    *IBE_REG &= ~pins;

    switch (intType) {
        case RISING_EDGE:  *IEV_REG |= pins; break;
        case FALLING_EDGE: break;
        case BOTH_EDGE:    *IBE_REG |= pins; break;
        case LOW_LEVEL:    *IS_REG  |= pins; break;
        case HIGH_LEVEL:   *IS_REG  |= pins; *IEV_REG |= pins; break;
        default:           break;
    }
}


static void setUnlock_base (uint32_t base, uint8_t pins) {
    *(vuint32 *)(base + LOCK_OFFSET) = LOCK_KEY;
    *(vuint32 *)(base + CR_OFFSET)  |= pins;
}

static void setLock_base (uint32_t base, uint8_t pins) {
    *(vuint32 *)(base + CR_OFFSET)  &= ~pins;
    *(vuint32 *)(base + LOCK_OFFSET) = LOW;    
}

static void setMode_base (uint32_t base, uint8_t pins, GpioMode mode) {
    if (mode == ANALOG) {
        *(vuint32 *)(base + DEN_OFFSET)   &= ~pins;
        *(vuint32 *)(base + AMSEL_OFFSET) |= pins;
    } else {
        *(vuint32 *)(base + AMSEL_OFFSET) &= ~pins;
        *(vuint32 *)(base + DEN_OFFSET)   |= pins;
    }
}

// === Initialization =========================================================

void gpioSetBus(uint8_t port, GpioBus bus) {
    if (bus == AHB) {
        SYSCTL_GPIOHBCTL_R |= (1 << port);
        port_uses_ahb[port] = true;
    } else {
        SYSCTL_GPIOHBCTL_R &= ~(1 << port);
        port_uses_ahb[port] = false;
    }
}

GpioStatus gpioInit(GpioConfig *cfg) {

    //error checks, enabling clock & getting base address
    if (cfg->port >= PORT_COUNT) return GPIO_ERR_INVL_PORT;
    if (cfg->pins == 0) return GPIO_ERR_INVL_PINS;
    if (cfg->alt > 15) return GPIO_ERR_INVL_ALT;

    clockEnable(&SYSCTL_RCGCGPIO_R, &SYSCTL_PRGPIO_R, cfg->port);
    uint32_t base = portBase(cfg->port);

    // Block JTAG pins (PC3:0) unless user explicitly unlocked them via gpioUnlock
    if (cfg->port == PORT_C) {
        uint8_t cr = *(vuint32 *)(base + CR_OFFSET);
        uint8_t jtag_conflict = (cfg->pins & 0x0F) & ~cr;
        if (jtag_conflict) return GPIO_ERR_JTAG;
    }
    
    uint8_t needsUnlock = cfg->pins & getLockedPins(cfg->port);

    if(needsUnlock) setUnlock_base(base, needsUnlock); 

    setAlt_base(base, cfg->pins, cfg->alt);
    setODrain_base(base, cfg->pins, cfg->openDrain);
    setInterrupt_base(base, cfg->pins, cfg->intType);
    setDir_base(base, cfg->pins, cfg->dir);
    setDrive_base(base, cfg->pins, cfg->drive, cfg->slew);
    setPull_base(base, cfg->pins, cfg->pull);
    setADC_base(base, cfg->pins, cfg->adc);
    setDMA_base(base, cfg->pins, cfg->dma);
    setMode_base(base, cfg->pins, cfg->mode); //last step of configuration

    //for pins that are auto-unlocked, make sure to lock after finishing configuration

    return GPIO_OK; 
}

GpioStatus gpioInitAll(GpioConfig *cfgs, uint8_t count) {
    uint8_t i;
    for (i = 0; i < count; i++) {
        GpioStatus s = gpioInit(&cfgs[i]);
        if (s != GPIO_OK) return s;
    }
    return GPIO_OK;
}

// === Data Operations ========================================================

void gpioWrite(uint8_t port, uint8_t mask, uint8_t value) {
    uint32_t base = portBase(port);
    *(vuint32 *)(base + (mask << 2)) = value;
}

uint8_t gpioRead(uint8_t port, uint8_t mask) {
    uint32_t base = portBase(port);
    return *(vuint32 *)(base + (mask << 2));
}

void gpioToggle(uint8_t port, uint8_t mask) {
    uint32_t base = portBase(port);
    *(vuint32 *)(base + (mask << 2)) ^= mask; 
}

void gpioWriteBus(uint8_t port, uint8_t mask, uint8_t value) {
    gpioWrite(port, mask, value << getStartBit(mask));
}

uint8_t gpioReadBus(uint8_t port, uint8_t mask) {
    return (gpioRead(port, mask) >> getStartBit(mask));
}

// === Unlocking and Locking ===================================================

void gpioUnlock(uint8_t port, uint8_t pins) {
    setUnlock_base(portBase(port), pins);
}

void gpioLock(uint8_t port, uint8_t pins) {
    setLock_base(portBase(port), pins); 
}

// === Bit-Band Access =========================================================

vuint32 *gpioBitBandAddr(uint8_t port, uint8_t pin) {
    uint32_t base = portBase(port);

    // pin must be a single-bit mask and port must use APB
    if (pin == 0 || ((pin & (pin - 1)) != 0) || port_uses_ahb[port]) return NULL;

    uint8_t bitNum = 0;
    uint8_t temp = pin;
    while (temp >>= 1) bitNum++;

    uint32_t byteOffset = (base + DATA_OFFSET) - 0x40000000;
    return (vuint32 *)(0x42000000 + (byteOffset << 5) + (bitNum << 2));
}

// === Interrupt Functions =====================================================

void gpioEnableInterrupt(uint8_t port, uint8_t pins) {
    uint32_t base = portBase(port);
    *(vuint32 *)(base + IM_OFFSET) |= pins;
}

void gpioDisableInterrupt(uint8_t port, uint8_t pins) {
    uint32_t base = portBase(port);
    *(vuint32 *)(base + IM_OFFSET) &= ~pins;
}

void gpioClearInterrupt(uint8_t port, uint8_t pins) {
    uint32_t base = portBase(port);
    *(vuint32 *)(base + ICR_OFFSET) = pins;
}

uint8_t gpioIntStatusRead(uint8_t port) {
    uint32_t base = portBase(port);
    return *(vuint32 *)(base + MIS_OFFSET);
}

// === Public Runtime Reconfiguration ==========================================
// These call through the _base variants if you need
// reconfigure individual settings after gpioInit.

void gpioSetDir(uint8_t port, uint8_t pins, GpioDir dir) {
    setDir_base(portBase(port), pins, dir);
}

void gpioSetDrive(uint8_t port, uint8_t pins, GpioDrive drive, bool slew) {
    setDrive_base(portBase(port), pins, drive, slew);
}

void gpioSetPull(uint8_t port, uint8_t pins, GpioPull pull) {
    setPull_base(portBase(port), pins, pull);
}

GpioStatus gpioSetAlt(uint8_t port, uint8_t pins, uint8_t alt) {
    if (alt > 15) return GPIO_ERR_INVL_ALT;
    setAlt_base(portBase(port), pins, alt);
    return GPIO_OK;
}

void gpioSetODrain(uint8_t port, uint8_t pins, bool drain) {
    setODrain_base(portBase(port), pins, drain);
}

void gpioSetInterrupt(uint8_t port, uint8_t pins, GpioIntType intType) {
    setInterrupt_base(portBase(port), pins, intType);
}

void gpioSetADCTrigger(uint8_t port, uint8_t pins, bool adc) {
    setADC_base(portBase(port), pins, adc); 
}

void gpioSetDMATrigger(uint8_t port, uint8_t pins, bool dma) {
    setDMA_base(portBase(port), pins, dma); 
}

void gpioSetMode(uint8_t port, uint8_t pins, GpioMode mode) {
    setMode_base(portBase(port), pins, mode); 
}
