#include "flash_test.h"
#include "w25q64.h"
#include <stdio.h>
#include <string.h>

#define TEST_ADDRESS 0x007FF000UL

void FlashTest_Run(void)
{
    static const uint8_t pattern[] = {0x00, 0xFF, 0x55, 0xAA, 0x12, 0x34, 0x56, 0x78};
    uint8_t buffer[64];
    uint8_t id[3];
    uint32_t offset;
    uint32_t i;
    HAL_StatusTypeDef status;

    status = W25Q64_ReadJedecId(id);
    if (status != HAL_OK || id[0] != 0xEF || id[1] != 0x40 || id[2] != 0x17)
    {
        printf("TEST FAIL: JEDEC ID check\r\n");
        return;
    }
    printf("Erasing external flash 0x7FF000..0x7FFFFF\r\n");
    status = W25Q64_EraseSector(TEST_ADDRESS);
    if (status != HAL_OK)
    {
        printf("TEST FAIL: erase status=%u\r\n", (unsigned)status);
        return;
    }
    for (offset = 0; offset < W25Q64_SECTOR_SIZE; offset += sizeof(buffer))
    {
        status = W25Q64_Read(TEST_ADDRESS + offset, buffer, sizeof(buffer));
        if (status != HAL_OK)
        {
            printf("TEST FAIL: erase read status=%u\r\n", (unsigned)status);
            return;
        }
        for (i = 0; i < sizeof(buffer); i++)
        {
            if (buffer[i] != 0xFFU)
            {
                printf("TEST FAIL: erase verify at 0x%06lX\r\n", TEST_ADDRESS + offset + i);
                return;
            }
        }
    }
    printf("ERASE PASS: 4096 bytes are FF\r\n");
    status = W25Q64_ProgramPage(TEST_ADDRESS, pattern, sizeof(pattern));
    if (status != HAL_OK)
    {
        printf("TEST FAIL: program status=%u\r\n", (unsigned)status);
        return;
    }
    status = W25Q64_Read(TEST_ADDRESS, buffer, sizeof(pattern));
    if (status != HAL_OK)
    {
        printf("TEST FAIL: read status=%u\r\n", (unsigned)status);
        return;
    }
    printf("READ:");
    for (i = 0; i < sizeof(pattern); i++)
    {
        printf(" %02X", (unsigned)buffer[i]);
    }
    printf("\r\n");
    if (memcmp(pattern, buffer, sizeof(pattern)) != 0)
    {
        printf("TEST FAIL: data mismatch\r\n");
        return;
    }
    printf("PROGRAM + READ PASS\r\n");
}

#define CROSS_PAGE_OFFSET  250U
#define CROSS_PAGE_LENGTH  300U

void FlashTest_RunCrossPage(void)
{
     
    static uint8_t pattern[CROSS_PAGE_LENGTH];
    uint8_t buffer[64];
    uint8_t id[3] = {0U, 0U, 0U};
    uint8_t expected;
    uint32_t offset;
    uint32_t position;
    uint32_t i;
    HAL_StatusTypeDef status;

    status = W25Q64_ReadJedecId(id);
    printf("TEST ID: status=%u, ID=%02X %02X %02X\r\n",
           (unsigned)status, (unsigned)id[0], (unsigned)id[1], (unsigned)id[2]);
    if (status != HAL_OK || id[0] != 0xEFU || id[1] != 0x40U || id[2] != 0x17U)
    {
        printf("CROSS PAGE FAIL: JEDEC ID check\r\n");
        return;
    }

    for (i = 0U; i < sizeof(pattern); i++)
    {
        pattern[i] = (uint8_t)(i ^ (i >> 8));
    }
    printf("Erasing external flash 0x7FF000..0x7FFFFF\r\n");
    status = W25Q64_EraseSector(TEST_ADDRESS);
    if (status != HAL_OK)
    {
        printf("CROSS PAGE FAIL: erase status=%u\r\n", (unsigned)status);
        return;
    }
    for (offset = 0U; offset < W25Q64_SECTOR_SIZE; offset += sizeof(buffer))
    {
        status = W25Q64_Read(TEST_ADDRESS + offset, buffer, sizeof(buffer));
        if (status != HAL_OK)
        {
            printf("CROSS PAGE FAIL: erase read status=%u\r\n", (unsigned)status);
            return;
        }
        for (i = 0U; i < sizeof(buffer); i++)
        {
            if (buffer[i] != 0xFFU)
            {
                printf("CROSS PAGE FAIL: erase verify at 0x%06lX\r\n",
                       TEST_ADDRESS + offset + i);
                return;
            }
        }
    }
    printf("ERASE PASS: 4096 bytes are FF\r\n");
    printf("Writing 300 bytes at 0x7FF0FA (6 + 256 + 38)\r\n");
    status = W25Q64_Write(TEST_ADDRESS + CROSS_PAGE_OFFSET, pattern, sizeof(pattern));
    if (status != HAL_OK)
    {
        printf("CROSS PAGE FAIL: write status=%u\r\n", (unsigned)status);
        return;
    }

     
    for (offset = 0U; offset < W25Q64_SECTOR_SIZE; offset += sizeof(buffer))
    {
        status = W25Q64_Read(TEST_ADDRESS + offset, buffer, sizeof(buffer));
        if (status != HAL_OK)
        {
            printf("CROSS PAGE FAIL: read status=%u\r\n", (unsigned)status);
            return;
        }
        for (i = 0U; i < sizeof(buffer); i++)
        {
            position = offset + i;
            expected = 0xFFU;
            if (position >= CROSS_PAGE_OFFSET &&
                position < CROSS_PAGE_OFFSET + CROSS_PAGE_LENGTH)
            {
                expected = pattern[position - CROSS_PAGE_OFFSET];
            }
            if (buffer[i] != expected)
            {
                printf("CROSS PAGE FAIL: at 0x%06lX expected=%02X actual=%02X\r\n",
                       TEST_ADDRESS + position, (unsigned)expected, (unsigned)buffer[i]);
                return;
            }
        }
    }
    printf("CROSS PAGE PASS: 300 bytes match; outside range remains FF\r\n");
}
