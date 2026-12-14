/**
 * This is the base uart implementation (default) 
*/

#include "uart.h"
#include "gpio.h"

// === defines & typedefs =======================================================

//Gpio defines for PD7 (since it's locked)
#define LOCK_OFFSET     0x520
#define CR_OFFSET       0x524
#define KEY             0x4C4F434B

#define AFSEL_OFFSET    0x420   // 1 = alternate fn, 0 = GPIO per bit
#define PCTL_OFFSET     0x52C   // 4-bit mux field per pin (Table 23-5)
#define DEN_OFFSET      0x51C   // Digital enable

#define CTL_OFFSET      0x030
#define CC_OFFSET       0xFC8
#define IBRD_OFFSET     0x024
#define FBRD_OFFSET     0x028
#define LCRH_OFFSET     0x02C


#define CLOCK_FREQ      40000000U   //40MHz clock
#define CLOCK_DIV       16          //Default (non-high speed clock divider)

#define UART0       (uint8_t)0
#define UART1       (uint8_t)1
#define UART2       (uint8_t)2
#define UART3       (uint8_t)3
#define UART4       (uint8_t)4
#define UART5       (uint8_t)5
#define UART6       (uint8_t)6
#define UART7       (uint8_t)7
#define UART_COUNT      8

#define PORT_A      (uint8_t)0  
#define PORT_B      (uint8_t)1
#define PORT_C      (uint8_t)2
#define PORT_D      (uint8_t)3
#define PORT_E      (uint8_t)4
#define PORT_F      (uint8_t)5
#define PORT_COUNT  6

#define PIN0        (uint8_t)0
#define PIN1        (uint8_t)1
#define PIN2        (uint8_t)2
#define PIN3        (uint8_t)3
#define PIN4        (uint8_t)4
#define PIN5        (uint8_t)5
#define PIN6        (uint8_t)6
#define PIN7        (uint8_t)7

typedef volatile uint32_t vuint32; 

static const uint32_t APB_BASES[PORT_COUNT] = {
    0x40004000, // PORT_A
    0x40005000, // PORT_B
    0x40006000, // PORT_C
    0x40007000, // PORT_D
    0x40024000, // PORT_E
    0x40025000  // PORT_F
};

static const uint32_t U_BASES_DEFAULT[PORT_COUNT] = {
    0x4000C000, // UART_0 DR_R value
    0x4000D000, // UART_1
    0x4000E000, // UART_2
    0x4000F000, // UART_3
    0x40010000, // UART_4
    0x40011000, // UART_5
    0x40012000, // UART_6
    0x40013000  // UART_7
};

// pg 1351 datasheet (gpio ports & pins)
static const uint8_t UART_GBASE_DEFAULT[UART_COUNT] = {
    PORT_A, PORT_B, PORT_D, PORT_C, PORT_C, PORT_E, PORT_D, PORT_E
};

static const uint8_t RX_DEFAULT[UART_COUNT] = {
    PIN0, PIN0, PIN6, PIN6, PIN4, PIN4, PIN4, PIN0
};

static const uint8_t TX_DEFAULT[UART_COUNT] = {
    PIN1, PIN1, PIN7, PIN7, PIN5, PIN5, PIN5, PIN1
};

// ====== Init helper functions ======================================

/** a) Enable the UART module gating clock using the RCGCUART register
 *  b) Enable the corresponding GPIO module clock
 *     Currently using switch statement
 *     Limitations: - It only supports default setup
 *  c) After enabling we wait until both peripherals are ready.
 *     We do this by checking the PR registers for the GPIO & UART
*/
static inline void clockEnable(uint8_t module) {
    
    SYSCTL_RCGCUART_R |= (1 << module);

    uint8_t port = UART_GBASE_DEFAULT[module];
    SYSCTL_RCGCGPIO_R |= (1 << port); //clock enable the gpio port for module

    while(!(SYSCTL_PRGPIO_R & (1 << port)) || !(SYSCTL_PRUART_R & (1 << module))) {}

}


static inline void setGpio(uint8_t module, uint32_t base) {
    uint8_t tx_pin = TX_DEFAULT[module]; 
    uint8_t rx_pin = RX_DEFAULT[module];

    //Checking if UART is 2 (needs unlock)
    if(module == UART2) {
        *(vuint32 *)(base + LOCK_OFFSET) = KEY; 
        *(vuint32 *)(base + CR_OFFSET) |= (1 << tx_pin); 
    }

    //Enabling AFSEL
    *(vuint32 *)(base + AFSEL_OFFSET) |= ((1 << rx_pin) | (1 << tx_pin));

    //Enabling PCTL
    //We clear by setting 0xF for each nibble and flipping the bits
    *(vuint32 *)(base + PCTL_OFFSET) &= ~((0xF << (rx_pin * 4)) | (0xF << (tx_pin * 4)));   //clear any alt funcs
    *(vuint32 *)(base + PCTL_OFFSET) |= (1 << (rx_pin * 4) | 1 << (tx_pin * 4));     //enable the rx & tx (default mode)

    //Enabling DEN
    *(vuint32 *)(base + DEN_OFFSET) |= ((1 << rx_pin) | (1 << tx_pin));
}

/**
 *  Parameters:
 *      base    - base of the UART module 
 *      br      - baud rate value 
 *      p       - piosc enable flag
 *      pt      - this is the parityType (n/a, odd, even)
 *      f       - fifo enable flag
 *      t       - two stop bits enable flag
 *      db      - number of bits for the data
 */
static inline uartStatus_t setUart(uint32_t base, uint32_t br, parityType_t pt, bool p, bool f, uint8_t db, bool t) {
    //Disable UART_CTL
    *(vuint32 *)(base + CTL_OFFSET) = 0;

    //Config
    //Set the CC register
    *(vuint32 *)(base + CC_OFFSET) = (p) ? UART_CC_CS_PIOSC : UART_CC_CS_SYSCLK;

    //With the assumption that the divisor is 16, set baud registers
    //Currently using a hardcoded freq of 40MHz but you can change it to your module's freq
    //Or alternatively, use a "get frequency" function if you have one
    //BRD = BRDI + BRDF = UARTSysClk / (ClkDiv * Baud Rate)
    //BRFD is done using integer math
    uint32_t baud_i = CLOCK_FREQ / (CLOCK_DIV * br);
    uint32_t remainder = CLOCK_FREQ % (CLOCK_DIV * br);     //this is BRFD
    uint32_t baud_f = ((remainder * 64) + (CLOCK_DIV * br / 2)) / (CLOCK_DIV * br);

    *(vuint32 *)(base + IBRD_OFFSET) = baud_i; 
    *(vuint32 *)(base + FBRD_OFFSET) = baud_f;

    //Setting LCRH
    uint32_t lcrh_val = 0;

    //Set the length of data
    switch(db) {
    case 5: lcrh_val = UART_LCRH_WLEN_5; break;
    case 6: lcrh_val = UART_LCRH_WLEN_6; break;
    case 7: lcrh_val = UART_LCRH_WLEN_7; break;
    case 8: lcrh_val = UART_LCRH_WLEN_8; break;
    default: return UART_ERR;   //invalid length entered
    }

    //fifo or 2 stop bit enable flag check
    if (f) lcrh_val |= UART_LCRH_FEN; 
    if (t) lcrh_val |= UART_LCRH_STP2;

    //parity type check
    switch (pt)
    {
        case PARITY_NONE:   lcrh_val &= ~UART_LCRH_PEN; break;
        case PARITY_ODD:    lcrh_val |= UART_LCRH_PEN; break; 
        case PARITY_EVEN:
            lcrh_val |= UART_LCRH_PEN;
            lcrh_val |= UART_LCRH_EPS; 
            break;
        default: return UART_ERR;
    }

    *(vuint32 *)(base + LCRH_OFFSET) = lcrh_val; 

    //enabling back the uartCTL
    *(vuint32 *)(base + CTL_OFFSET) = UART_CTL_RXE | UART_CTL_TXE | UART_CTL_UARTEN;

    return UART_OK;
}

// ====== Function implementation =========================================

uartStatus_t uartInit(uartConfig *cfg) {

    //Error check if the module is valid (0 through 7)
    if (cfg->module < UART0 ||cfg->module > UART7) return UART_ERR; 

    //Enable the clocks
    clockEnable(cfg->module);

    uint32_t p_base = APB_BASES[UART_GBASE_DEFAULT[cfg->module]];
    uint32_t u_base = U_BASES_DEFAULT[cfg->module];

    //Enable GPIO
    setGpio(cfg->module, p_base); 

    //Enable UART
    uartStatus_t STATUS = setUart(u_base, cfg->baud_rate, cfg->parity, cfg->piosc_en, cfg->fifo_en, cfg->data_bits, cfg->stop2_en);

    return STATUS;
}