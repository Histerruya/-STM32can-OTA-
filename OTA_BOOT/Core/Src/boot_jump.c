#include "boot_jump.h"
#include "stm32f1xx_hal.h"

#define APP_ADDRESS   0x08004000UL
#define APP_FLASH_END 0x08010000UL
#define SRAM_START    0x20000000UL
#define SRAM_END      0x20005000UL

 
static __asm void Boot_EnterApp(uint32_t stack_pointer, uint32_t reset_handler)
{
    MSR MSP, r0
    CPSIE i
    BX r1
}

 



void Boot_TryJumpToApp(void)
{
    uint32_t stack_pointer = *(volatile uint32_t *)APP_ADDRESS;
    uint32_t reset_handler = *(volatile uint32_t *)(APP_ADDRESS + 4UL);
    uint32_t code_address = reset_handler & ~1UL;
    uint32_t i;
    if (stack_pointer <= SRAM_START || stack_pointer > SRAM_END ||
        (stack_pointer & 7UL) != 0UL || (reset_handler & 1UL) == 0UL ||
        code_address < APP_ADDRESS + 8U || code_address >= APP_FLASH_END) return;
     
    if (HAL_RCC_DeInit() != HAL_OK) return;
    (void)HAL_DeInit();
    __disable_irq();
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;
    for (i = 0U; i < 8U; i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    SCB->VTOR = APP_ADDRESS;
    __set_CONTROL(0U);
    __DSB();
    __ISB();
    Boot_EnterApp(stack_pointer, reset_handler);
}
