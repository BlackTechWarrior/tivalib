
/** TivaLib - Library for TM4C123GH6PM microcontroller peripherals
 *  Author: Pete
 *  Contains the public API headers for all peripheral drivers. 
 *  Include this in your main.c to access all drivers.
 */ 

#ifndef TIVALIB_H
#define TIVALIB_H

#include "tm4c123gh6pm.h"   // Base addresses, bit definitions, & hardware-specific details
#include "types.h"          // Common type definitions (e.g., vuint32)
#include "clock.h"          // System clock configuration and control    
#include "gpio.h"           // General Purpose I/O pin configuration and control
#include "nvic.h"           // Nested Vectored Interrupt Controller functions
#include "systick.h"        // SysTick timer configuration and control
#include "uart.h"           // UART serial configuration and control

#endif
