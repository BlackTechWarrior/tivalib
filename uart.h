
/** 
 * This is the API implementation of the uart module 
 * Author: Peter
 */

#ifndef UART_H
#define UART_H

// These are the includes that are needed (eg., for types)
#include <stdint.h>
#include <stdbool.h>
#include "tm4c123gh6pm.h"

// These are the definations of the UART modules based on their clock values
// More values will be added as needed
// Currently, at it's state with more UARTS, this will increase "dramatically"
// Therefore, planning to make it concise

/** 
 * Typedefs that we will used to make the 
 * code more readable
 * 
 * Using casted defines is so that we can be memory-constrained
 */
// ===========================================================================
#define UART_OK     (uint8_t)0
#define UART_ERR    (uint8_t)1
typedef uint8_t     uartStatus_t;

#define PARITY_NONE (uint8_t)0
#define PARITY_EVEN (uint8_t)1
#define PARITY_ODD  (uint8_t)2
typedef uint8_t     parityType_t;

typedef struct {
    uint8_t         module;     //Index (0-7) of the UART module to enable
    parityType_t    parity;     //Set to enable the parity that you want for your UART module
    uint8_t         data_bits;  //Set the number of data bits (default 5)
    uint32_t        baud_rate;  //Baud rate that we set the config to
    bool            fifo_en;    //Set high if you want to use FIFO for the initialized UART
    bool            piosc_en;   //Set high if you want to use PIOSC instead of system clock
    bool            stop2_en;   //Set high to change the stop bits to 2
} uartConfig; 

// ===========  Function definitions ==============================================

/**
 * This function is used to initialize a uart module
 *   uartInit(.module = UART0, .baud = 111520 //... other non-default changes)
 *   We return a pointer to the config so that we aren't copying the values but 
 *   instead referencing them
 */
uartStatus_t uartInit(uartConfig *cfg); 

#endif //UART_H_
