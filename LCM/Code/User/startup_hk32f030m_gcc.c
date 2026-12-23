#include <stdint.h>

extern int main(void);
extern void SystemInit(void);
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;
extern uint32_t _estack;

void Reset_Handler(void);
void Default_Handler(void);
void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

#define WEAK_IRQ(name) void name(void) __attribute__((weak, alias("Default_Handler")))
WEAK_IRQ(WWDG_IRQHandler);
WEAK_IRQ(EXTI11_IRQHandler);
WEAK_IRQ(FLASH_IRQHandler);
WEAK_IRQ(RCC_IRQHandler);
WEAK_IRQ(EXTI0_IRQHandler);
WEAK_IRQ(EXTI1_IRQHandler);
WEAK_IRQ(EXTI2_IRQHandler);
WEAK_IRQ(EXTI3_IRQHandler);
WEAK_IRQ(EXTI4_IRQHandler);
WEAK_IRQ(EXTI5_IRQHandler);
WEAK_IRQ(TIM1_BRK_IRQHandler);
WEAK_IRQ(ADC1_IRQHandler);
WEAK_IRQ(TIM1_UP_TRG_COM_IRQHandler);
WEAK_IRQ(TIM1_CC_IRQHandler);
WEAK_IRQ(TIM2_IRQHandler);
WEAK_IRQ(TIM6_IRQHandler);
WEAK_IRQ(EXTI6_IRQHandler);
WEAK_IRQ(EXTI7_IRQHandler);
WEAK_IRQ(I2C1_IRQHandler);
WEAK_IRQ(SPI1_IRQHandler);
WEAK_IRQ(USART1_IRQHandler);

__attribute__((section(".isr_vector"), used))
const uintptr_t interrupt_vectors[] = {
	(uintptr_t)&_estack,
	(uintptr_t)Reset_Handler,
	(uintptr_t)NMI_Handler,
	(uintptr_t)HardFault_Handler,
	0, 0, 0, 0, 0, 0, 0,
	(uintptr_t)SVC_Handler,
	0, 0,
	(uintptr_t)PendSV_Handler,
	(uintptr_t)SysTick_Handler,
	(uintptr_t)WWDG_IRQHandler,
	0,
	(uintptr_t)EXTI11_IRQHandler,
	(uintptr_t)FLASH_IRQHandler,
	(uintptr_t)RCC_IRQHandler,
	(uintptr_t)EXTI0_IRQHandler,
	(uintptr_t)EXTI1_IRQHandler,
	(uintptr_t)EXTI2_IRQHandler,
	(uintptr_t)EXTI3_IRQHandler,
	(uintptr_t)EXTI4_IRQHandler,
	(uintptr_t)EXTI5_IRQHandler,
	(uintptr_t)TIM1_BRK_IRQHandler,
	(uintptr_t)ADC1_IRQHandler,
	(uintptr_t)TIM1_UP_TRG_COM_IRQHandler,
	(uintptr_t)TIM1_CC_IRQHandler,
	(uintptr_t)TIM2_IRQHandler,
	0,
	(uintptr_t)TIM6_IRQHandler,
	0, 0, 0,
	(uintptr_t)EXTI6_IRQHandler,
	(uintptr_t)EXTI7_IRQHandler,
	(uintptr_t)I2C1_IRQHandler,
	0,
	(uintptr_t)SPI1_IRQHandler,
	0,
	(uintptr_t)USART1_IRQHandler,
	0, 0, 0, 0
};

void Reset_Handler(void)
{
	uint32_t *src = &_sidata;
	uint32_t *dst;

	for (dst = &_sdata; dst < &_edata; ++dst) {
		*dst = *src++;
	}
	for (dst = &_sbss; dst < &_ebss; ++dst) {
		*dst = 0;
	}

	SystemInit();
	(void)main();
	for (;;) {
	}
}

void Default_Handler(void)
{
	for (;;) {
	}
}
