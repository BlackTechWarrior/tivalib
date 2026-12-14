/**
 * nvic.c - Nested Vectored Interrupt Control Driver Implementation for TM4C123GH6PM
 */
#include "nvic.h"

// === Private Helper Macros ==================================================
/** Calculate the register index and bit position for a given IRQ number. */
#define NVIC_REG_INDEX(irq)   ((irq) / 32)
#define NVIC_BIT_POS(irq)     ((irq) % 32)

// === Public Functions =======================================================

void nvicEnable(uint8_t irq) {
    *((vuint32 *)(NVIC_EN_BASE + 4 * NVIC_REG_INDEX(irq))) = (1U << NVIC_BIT_POS(irq));
}

void nvicDisable(uint8_t irq) {
    *((vuint32 *)(NVIC_DIS_BASE + 4 * NVIC_REG_INDEX(irq))) = (1U << NVIC_BIT_POS(irq));
}

void nvicSetPriority(uint8_t irq, uint8_t priority) {
    uint8_t regIndex = irq / 4;
    uint8_t bitShift = (irq % 4) * 8 + 5;       //priority is the top 3 bits (0-7)
    vuint32 *priReg = (vuint32 *)(NVIC_PRI_BASE + 4 * regIndex);

    *priReg = (*priReg & ~(0x7U << bitShift)) | ((priority & 0x7U) << bitShift);
}

uint8_t nvicGetPriority(uint8_t irq) {
    uint8_t regIndex = irq / 4;
    uint8_t bitShift = (irq % 4) * 8 + 5;
    vuint32 *priReg = (vuint32 *)(NVIC_PRI_BASE + 4 * regIndex);

    return (*priReg >> bitShift) & 0x7U;
}

void nvicSetPendSVPriority(uint8_t priority) {
    vuint32 *syspri3 = (vuint32 *)NVIC_SYSPRI3;
    *syspri3 = (*syspri3 & ~(0x7U << 21)) | ((priority & 0x7U) << 21);
}

void nvicSWTrigger(uint8_t irq) {
    *((vuint32 *)NVIC_SWTRIG) = irq;
}

bool nvicIsActive(uint8_t irq) {
    return (*((vuint32 *)(NVIC_ACTIVE_BASE + 4 * NVIC_REG_INDEX(irq))) & (1U << NVIC_BIT_POS(irq))) != 0;
}

bool nvicIsPending(uint8_t irq) {
    return (*((vuint32 *)(NVIC_PEND_BASE + 4 * NVIC_REG_INDEX(irq))) & (1U << NVIC_BIT_POS(irq))) != 0;
}

void nvicSetPending(uint8_t irq) {
    *((vuint32 *)(NVIC_PEND_BASE + 4 * NVIC_REG_INDEX(irq))) = (1U << NVIC_BIT_POS(irq));
}

void nvicClearPending(uint8_t irq) {
    *((vuint32 *)(NVIC_UNPEND_BASE + 4 * NVIC_REG_INDEX(irq))) = (1U << NVIC_BIT_POS(irq));
}