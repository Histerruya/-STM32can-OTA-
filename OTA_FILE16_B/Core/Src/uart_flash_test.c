#include "uart_flash_test.h"
#include "w25q64.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>

#define UART_FLASH_TEST_ADDRESS  0x007FF000UL
#define UART_FLASH_TEST_LENGTH   16U
#define UART_FLASH_RX_TIMEOUT    30000U

void UARTFlashTest_Run(void)
{
    uint8_t received[UART_FLASH_TEST_LENGTH];
    uint8_t readback[UART_FLASH_TEST_LENGTH];
    uint8_t id[3] = {0U, 0U, 0U};
    uint32_t i;
    HAL_StatusTypeDef status;

    status = W25Q64_ReadJedecId(id);
    if (status != HAL_OK || id[0] != 0xEFU || id[1] != 0x40U || id[2] != 0x17U)
    {
        printf("UART FLASH FAIL: ID status=%u, ID=%02X %02X %02X\r\n",
               (unsigned)status, (unsigned)id[0], (unsigned)id[1], (unsigned)id[2]);
        return;
    }

     

    __HAL_UART_CLEAR_OREFLAG(&huart1);
    printf("READY: send exactly 16 bytes within 30 s; no CR/LF.\r\n");
    status = HAL_UART_Receive(&huart1, received, sizeof(received), UART_FLASH_RX_TIMEOUT);
    if (status != HAL_OK)
    {
        __HAL_UART_CLEAR_OREFLAG(&huart1);
        printf("UART FLASH FAIL: receive status=%u; flash unchanged.\r\n",
               (unsigned)status);
        return;
    }

    printf("RX:");
    for (i = 0U; i < sizeof(received); i++)
    {
        printf(" %02X", (unsigned)received[i]);
    }
    printf("\r\nErasing external flash 0x7FF000..0x7FFFFF\r\n");
    status = W25Q64_EraseSector(UART_FLASH_TEST_ADDRESS);
    if (status != HAL_OK)
    {
        printf("UART FLASH FAIL: erase status=%u\r\n", (unsigned)status);
        return;
    }
    status = W25Q64_Write(UART_FLASH_TEST_ADDRESS, received, sizeof(received));
    if (status != HAL_OK)
    {
        printf("UART FLASH FAIL: write status=%u\r\n", (unsigned)status);
        return;
    }
    status = W25Q64_Read(UART_FLASH_TEST_ADDRESS, readback, sizeof(readback));
    if (status != HAL_OK)
    {
        printf("UART FLASH FAIL: read status=%u\r\n", (unsigned)status);
        return;
    }
    printf("READ:");
    for (i = 0U; i < sizeof(readback); i++)
    {
        printf(" %02X", (unsigned)readback[i]);
    }
    printf("\r\n");
    if (memcmp(received, readback, sizeof(received)) != 0)
    {
        printf("UART FLASH FAIL: data mismatch\r\n");
        return;
    }
    printf("UART FLASH PASS: 16 received bytes stored and verified.\r\n");
}
