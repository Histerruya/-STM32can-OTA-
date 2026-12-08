 


#include "w25q64.h"
#include "main.h"
#include "spi.h"
#include <string.h>

#define W25Q64_CMD_READ_JEDEC_ID  0x9FU
#define W25Q64_TIMEOUT_MS         20U

HAL_StatusTypeDef W25Q64_ReadJedecId(uint8_t id[3])
{
     
    uint8_t tx[4] = {W25Q64_CMD_READ_JEDEC_ID, 0xFFU, 0xFFU, 0xFFU};
    uint8_t rx[4];
    HAL_StatusTypeDef status;

    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, sizeof(tx), W25Q64_TIMEOUT_MS);
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_SET);

    if (status == HAL_OK)
    {
        id[0] = rx[1];
        id[1] = rx[2];
        id[2] = rx[3];
    }
    return status;
}

 
static HAL_StatusTypeDef W25Q64_ReadStatus1(uint8_t *value)
{
    uint8_t tx[2] = {0x05U, 0xFFU};
    uint8_t rx[2];
    HAL_StatusTypeDef status;

    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2U, W25Q64_TIMEOUT_MS);
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_SET);
    if (status == HAL_OK)
    {
        *value = rx[1];
    }
    return status;
}

static HAL_StatusTypeDef W25Q64_WaitReady(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    uint8_t value;
    HAL_StatusTypeDef status;

    do
    {
        status = W25Q64_ReadStatus1(&value);
        if (status != HAL_OK)
        {
            return status;
        }
        if ((value & 0x01U) == 0U)
        {
            return HAL_OK;
        }
    } while ((uint32_t)(HAL_GetTick() - start) < timeout_ms);
    return HAL_TIMEOUT;
}

static HAL_StatusTypeDef W25Q64_WriteEnable(void)
{
    uint8_t command = 0x06U;
    uint8_t value;
    HAL_StatusTypeDef status = W25Q64_WaitReady(1000U);

    if (status != HAL_OK)
    {
        return status;
    }
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(&hspi1, &command, 1U, W25Q64_TIMEOUT_MS);
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_SET);
    if (status != HAL_OK)
    {
        return status;
    }
    status = W25Q64_ReadStatus1(&value);
    if (status != HAL_OK)
    {
        return status;
    }
    if ((value & 0x02U) == 0U)
    {
        return HAL_ERROR;
    }
    return HAL_OK;
}

HAL_StatusTypeDef W25Q64_Read(uint32_t address, uint8_t *data, uint16_t length)
{
    uint8_t header[4] = {0x03U, (uint8_t)(address >> 16),
                        (uint8_t)(address >> 8), (uint8_t)address};
    HAL_StatusTypeDef status;

    if (data == NULL || length == 0U || address >= W25Q64_CAPACITY ||
        length > W25Q64_CAPACITY - address)
    {
        return HAL_ERROR;
    }
    status = W25Q64_WaitReady(1000U);
    if (status != HAL_OK)
    {
        return status;
    }
     
    memset(data, 0xFF, length);
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(&hspi1, header, sizeof(header), W25Q64_TIMEOUT_MS);
    if (status == HAL_OK)
    {
        status = HAL_SPI_Receive(&hspi1, data, length, 1000U);
    }
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_SET);
    return status;
}

HAL_StatusTypeDef W25Q64_EraseSector(uint32_t address) 
{
    uint8_t header[4] = {0x20U, (uint8_t)(address >> 16),
                        (uint8_t)(address >> 8), (uint8_t)address};
    HAL_StatusTypeDef status;

    if (address >= W25Q64_CAPACITY || address % W25Q64_SECTOR_SIZE != 0U)
    {
        return HAL_ERROR;
    }
    status = W25Q64_WriteEnable();
    if (status != HAL_OK)
    {
        return status;
    }
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(&hspi1, header, sizeof(header), W25Q64_TIMEOUT_MS);
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_SET);
    if (status != HAL_OK)
    {
        return status;
    }
    return W25Q64_WaitReady(1000U);
}

HAL_StatusTypeDef W25Q64_ProgramPage(uint32_t address, const uint8_t *data,
                                    uint16_t length)
{
    uint8_t header[4] = {0x02U, (uint8_t)(address >> 16),
                        (uint8_t)(address >> 8), (uint8_t)address};
    HAL_StatusTypeDef status;

    if (data == NULL || length == 0U || address >= W25Q64_CAPACITY ||
        length > W25Q64_CAPACITY - address ||
        length > W25Q64_PAGE_SIZE - address % W25Q64_PAGE_SIZE)
    {
        return HAL_ERROR;
    }
    status = W25Q64_WriteEnable();
    if (status != HAL_OK)
    {
        return status;
    }
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(&hspi1, header, sizeof(header), W25Q64_TIMEOUT_MS);
    if (status == HAL_OK)
    {
        status = HAL_SPI_Transmit(&hspi1, data, length, W25Q64_TIMEOUT_MS);
    }
    HAL_GPIO_WritePin(W25Q_CS_GPIO_Port, W25Q_CS_Pin, GPIO_PIN_SET);
    if (status != HAL_OK)
    {
        return status;
    }
    return W25Q64_WaitReady(100U);
}

 
HAL_StatusTypeDef W25Q64_Write(uint32_t address, const uint8_t *data,
                             uint32_t length)
{
    uint16_t chunk;
    HAL_StatusTypeDef status;

    if (data == NULL || length == 0U || address >= W25Q64_CAPACITY ||
        length > W25Q64_CAPACITY - address)
    {
        return HAL_ERROR;
    }
    while (length > 0U)
    {
         
        chunk = (uint16_t)(W25Q64_PAGE_SIZE - address % W25Q64_PAGE_SIZE);
        if (length < chunk)
        {
            chunk = (uint16_t)length;
        }
        status = W25Q64_ProgramPage(address, data, chunk);
        if (status != HAL_OK)
        {
            return status;
        }
        address += chunk;
        data += chunk;
        length -= chunk;
    }
    return HAL_OK;
}
