#include "can_demo.h"
#include "can_link.h"
#include "board_role.h"
#include "main.h"
#include <stdio.h>

static uint8_t ready;

void CAN_DemoInit(void)
{
    HAL_StatusTypeDef status = CAN_LinkInit();
    ready = (status == HAL_OK);
    printf("BOARD %s: CAN 500k Normal, init=%u\r\n",
           BOARD_IS_SENDER ? "B TX" : "A RX", (unsigned)status);
}

void CAN_DemoStep(void)
{
#if BOARD_IS_SENDER
    static uint32_t last_tick;
    static uint8_t sequence;
    uint8_t data[8] = {0x42U, 0U, 0x12U, 0x34U, 0x56U, 0x78U, 0xAAU, 0x55U};
    HAL_StatusTypeDef status;
    if (!ready || (uint32_t)(HAL_GetTick() - last_tick) < 1000U) return;
    last_tick = HAL_GetTick();
    data[1] = sequence;
    status = CAN_LinkSend(0x123U, data);
    if (status == HAL_OK)
    {
        printf("B TX OK: ID=123 seq=%u\r\n", (unsigned)sequence);
        sequence++;
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
    }
    else
    {
        printf("B TX FAIL: status=%u ESR=%08lX\r\n",
               (unsigned)status, CAN_LinkErrorStatus());
    }
#else
    CAN_RxHeaderTypeDef header;
    uint8_t data[8];
    uint32_t i;
    HAL_StatusTypeDef status;
    if (!ready) return;
    status = CAN_LinkReceive(&header, data);
    if (status == HAL_BUSY) return;
    if (status != HAL_OK)
    {
        printf("A RX FAIL: status=%u\r\n", (unsigned)status);
        return;
    }
    if (header.IDE != CAN_ID_STD || header.RTR != CAN_RTR_DATA ||
        header.StdId != 0x123U || header.DLC != 8U) return;
    printf("A RX: ID=123 DLC=8 DATA:");
    for (i = 0U; i < 8U; i++) printf(" %02X", (unsigned)data[i]);
    printf("\r\n");
    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
#endif
}
