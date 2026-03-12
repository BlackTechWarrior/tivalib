/**
 * nvic.h - NVIC (Nested Vectored Interrupt Controller) interface for TM4C123GH6PM
 * Provides functions to enable/disable interrupts, set priorities, and manage pending status.
 * Author:  Pete
 * 
 */

#ifndef NVIC_H
#define NVIC_H

#include <stdint.h>
#include <stdbool.h>

#ifndef VUINT32_DEFINED
#define VUINT32_DEFINED
typedef volatile uint32_t vuint32;
#endif

// === Register Base Addresses ================================================
#define NVIC_EN_BASE     0xE000E100  // EN0-EN4:     enable interrupts (write-1-to-enable)
#define NVIC_DIS_BASE    0xE000E180  // DIS0-DIS4:   disable interrupts (write-1-to-disable)
#define NVIC_PEND_BASE   0xE000E200  // PEND0-PEND4: set pending (write-1-to-pend)
#define NVIC_UNPEND_BASE 0xE000E280  // UNPEND0-UNPEND4: clear pending (write-1-to-clear)
#define NVIC_ACTIVE_BASE 0xE000E300  // ACTIVE0-ACTIVE4: active status (read-only)
#define NVIC_PRI_BASE    0xE000E400  // PRI0-PRI34:  priority registers (4 IRQs per register)
#define NVIC_SWTRIG      0xE000EF00  // Software trigger: write raw IRQ number to pend

// === System Exception Priority Registers ====================================
#define NVIC_SYSPRI1     0xE000ED18  // Memory Mgmt (bits 7:5), Bus Fault (15:13), Usage Fault (23:21)
#define NVIC_SYSPRI2     0xE000ED1C  // SVCall (bits 31:29)
#define NVIC_SYSPRI3     0xE000ED20  // Debug Monitor (7:5), PendSV (23:21), SysTick (31:29)

// === Interrupt Enable/Disable ===============================================

/**
 * Enable an interrupt in the NVIC. Takes the IRQ number.
 *   nvicEnable(GPIO_IRQ_PORTF);
 */
void nvicEnable(uint8_t irq);

/**
 * Disable an interrupt in the NVIC. Takes the IRQ number.
 *   nvicDisable(GPIO_IRQ_PORTF);
 */
void nvicDisable(uint8_t irq);

// === Priority Management ====================================================

/**
 * Set the priority of an interrupt. Takes the IRQ number and a priority (0-7).
 *   nvicSetPriority(GPIO_IRQ_PORTF, 3);
 */
void nvicSetPriority(uint8_t irq, uint8_t priority);

/**
 * Read the priority of an interrupt. Returns a value from 0 (highest) to 7 (lowest).
 *   uint8_t pri = nvicGetPriority(GPIO_IRQ_PORTF);
 */
uint8_t nvicGetPriority(uint8_t irq);

/**
 * Set PendSV interrupt priority (0-7). Writes to SYSPRI3 bits [23:21].
 * Typically set to lowest priority for context switching in RTOS designs.
 *   nvicSetPendSVPriority(7);
 */
void nvicSetPendSVPriority(uint8_t priority);

// === Pending Management =====================================================

/**
 * Set an interrupt as pending. Valid from both thread and handler mode.
 * Useful for software-triggered interrupts or deferred processing.
 *   nvicSetPending(GPIO_IRQ_PORTF);
 */
void nvicSetPending(uint8_t irq);

/**
 * Clear the pending status of an interrupt. Useful when discarding a pending
 * interrupt without servicing it, such as during peripheral reinitialization.
 *   nvicClearPending(GPIO_IRQ_PORTF);
 */
void nvicClearPending(uint8_t irq);

/**
 * Read the pending status of an interrupt. Returns true if pending.
 *   if (nvicIsPending(GPIO_IRQ_PORTF)) { ... }
 */
bool nvicIsPending(uint8_t irq);

// === Status =================================================================

/**
 * Read the active status of an interrupt. Returns true if the ISR is currently executing.
 *   if (nvicIsActive(GPIO_IRQ_PORTF)) { ... }
 */
bool nvicIsActive(uint8_t irq);

// === Software Trigger =======================================================

/**
 * Trigger an interrupt via the SWTRIG register. Writes the raw IRQ number
 * directly — no bit math, hardware pends it automatically.
 *   nvicSWTrigger(GPIO_IRQ_PORTF);
 */
void nvicSWTrigger(uint8_t irq);

// === Global Interrupt Control (ARM Core) ====================================

/**
 * Disable all interrupts globally via PRIMASK. Kill switch.
 * No interrupts will fire until nvicGlobalEnable() is called.
 */
static inline void nvicGlobalDisable(void) {
    __asm volatile ("CPSID I" ::: "memory");
}

/**
 * Re-enable all interrupts globally via PRIMASK.
 */
static inline void nvicGlobalEnable(void) {
    __asm volatile ("CPSIE I" ::: "memory");
}

/**
 * Set BASEPRI — mask all interrupts with priority >= the given level.
 * More surgical than the global kill switch: only blocks lower-priority
 * interrupts while letting higher-priority ones through.
 *   nvicSetBasePri(3);  // Only priorities 0-2 can fire
 *   nvicSetBasePri(0);  // Disable BASEPRI masking (allow all)
 */
static inline void nvicSetBasePri(uint8_t priority) {
    uint32_t val = (uint32_t)(priority & 0x7U) << 5;
    __asm volatile ("MSR BASEPRI, %0" : : "r"(val) : "memory");
}

/**
 * Read current BASEPRI value. Returns 0 if no priority masking is active.
 */
static inline uint8_t nvicGetBasePri(void) {
    uint32_t val;
    __asm volatile ("MRS %0, BASEPRI" : "=r"(val));
    return (uint8_t)((val >> 5) & 0x7U);
}

// === Critical Section (Nesting-Safe) ========================================

/**
 * Enter a critical section by disabling all interrupts via PRIMASK.
 * Returns the previous PRIMASK state — pass it to nvicExitCritical() to restore.
 * Supports nesting: each enter/exit pair restores the exact prior state.
 *
 *   uint32_t key = nvicEnterCritical();
 *   sharedVar++;  // safe from ISR interference
 *   nvicExitCritical(key);
 */
static inline uint32_t nvicEnterCritical(void) {
    uint32_t prev;
    __asm volatile ("MRS %0, PRIMASK" : "=r"(prev) :: "memory");
    __asm volatile ("CPSID I" ::: "memory");
    return prev;
}

/**
 * Exit a critical section by restoring the previous PRIMASK state.
 * Must be called with the value returned by nvicEnterCritical().
 *   nvicExitCritical(key);
 */
static inline void nvicExitCritical(uint32_t prev) {
    __asm volatile ("MSR PRIMASK, %0" : : "r"(prev) : "memory");
}

#endif // NVIC_H
