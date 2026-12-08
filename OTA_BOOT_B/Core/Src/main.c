#include "main.h"
#include "boot_jump.h"

int main(void)
{
    SCB->VTOR = FLASH_BASE;
    HAL_Init();
    Boot_TryJumpToApp();
    while (1) { }
}

void Error_Handler(void)
{
    __disable_irq();
    while (1) { }
}
