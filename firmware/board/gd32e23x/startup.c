/* Cortex-M23 startup for GD32E230: vector table, .data/.bss init, minimal libc. */
#include <stddef.h>
#include <stdint.h>

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;
int main(void);

void Reset_Handler(void);
void Default_Handler(void);
void HardFault_Handler(void);
void SysTick_Handler(void);
void USART0_IRQHandler(void);
void USART1_IRQHandler(void);

#define WEAK_ALIAS __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void) WEAK_ALIAS;
void SVC_Handler(void) WEAK_ALIAS;
void PendSV_Handler(void) WEAK_ALIAS;

typedef void (*vector_t)(void);

__attribute__((section(".isr_vector"), used))
const vector_t vector_table[16 + 32] = {
    (vector_t)(uintptr_t)&_estack,
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    0, 0, 0, 0, 0, 0, 0,
    SVC_Handler,
    0, 0,
    PendSV_Handler,
    SysTick_Handler,
    /* IRQ 0..31: only the ones we use are populated, the rest trap in Default_Handler */
    [16 + 0 ... 16 + 31] = Default_Handler,
    [16 + 27] = USART0_IRQHandler,
    [16 + 28] = USART1_IRQHandler,
};

void Reset_Handler(void)
{
    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss;) *dst++ = 0;
    main();
    for (;;) {}
}

/* Unexpected interrupt or fault: hang; the watchdog resets the chip. */
void Default_Handler(void) { for (;;) {} }
void HardFault_Handler(void) { for (;;) {} }

/* GCC may emit calls to these even with -ffreestanding. */
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *o = d; const uint8_t *i = s;
    while (n--) *o++ = *i++;
    return d;
}

void *memset(void *d, int c, size_t n)
{
    uint8_t *o = d;
    while (n--) *o++ = (uint8_t)c;
    return d;
}
