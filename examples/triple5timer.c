/**
 * main.c 
 * This example uses the SysTick timer to measure the period and duty cycle of a signal on PC4.
 * This signal is for the 555 timer
 */

#include "../clock.h"
#include "../gpio.h"
#include "../nvic.h"
#include "../systick.h"

// global variables
vuint32 t_rise1 = 0;
vuint32 count = 0;
vuint32 t_rise2 = 0;
vuint32 t_fall = 0;
vuint32 high_t = 0;
vuint32 low_t  = 0;
vuint32 periodTicks = 0;
volatile float periodSeconds = 0;
volatile float duty_cycle = 0;

// Pin defines
#define SIGNAL_PORT PORT_C
#define SIGNAL_PIN  PIN4
#define PIN_HIGH()  (gpioRead(SIGNAL_PORT, SIGNAL_PIN))


int main(void) {
    clockInit(MHZ(40));

    systickEnableRaw(0xFFFFFF, SYSTICK_PIOSC4);
    systickDisableInterrupt();

    // Updated gpioInit to take a pointer to a config struct
    // gpioConfig is initialized with default gpio settings, except for port and pins
    gpioInit(&(GpioConfig){
        .port = SIGNAL_PORT,
        .pins = SIGNAL_PIN
    });


    while (1) {
        //constant loop while the pin read is 0
        while(!(PIN_HIGH()));

        //if here, it means that we have had a rising edge
        //there we snapshot the systick count
        t_rise1 = systickGetCount();

        //constant loop while the pin read is 1
        while(PIN_HIGH());

        //if here, it means that we have had a falling edge
        //snapshot the value, and get the high time
        t_fall = systickGetCount();
        high_t = SYSTICK_DIFF(t_rise1, t_fall);

        //constant loop while the pin read is 0 again
        while(!(PIN_HIGH()));

        //if here, it means that we have had the 2nd rising edge
        //snap shot value, get low time, get period & duty cycle
        t_rise2 = systickGetCount();

        low_t = SYSTICK_DIFF(t_fall, t_rise2);
        periodTicks = SYSTICK_DIFF(t_rise1, t_rise2);
        periodSeconds = ((float) periodTicks) / PIOSC4_FREQ;
        duty_cycle = (high_t * 100.0f) / (float)periodTicks;
    }

    //return 0; // never reached
}
