#include "flash_store16.h"
#include "w25q64.h"
#include "usart.h"
#include <string.h>

#define STORE_ADDRESS FLASH_STORE_ADDRESS
#define EEPROM_DEVICE (0x50U << 1)  
#define EEPROM_RECORD_ADDRESS 0U
#define RECORD_SIZE 16U
#define RECORD_VERSION 3U
 

#define RECORD_PENDING 1U
#define RECORD_READY 2U
#define RECORD_INSTALLED 3U
#define RECORD_INSTALLING 4U
static I2C_HandleTypeDef eeprom_i2c;
static uint8_t eeprom_ready;
static uint8_t store_active;
static uint16_t store_length;
static uint16_t store_crc;
static uint32_t store_written;

 


static uint16_t CRCUpdate(uint16_t crc, const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint32_t bit;
    for (i = 0U; i < length; i++)
    {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (bit = 0U; bit < 8U; bit++)
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
    }
    return crc;
}

 
static HAL_StatusTypeDef EEPROM_WaitReady(void)
{
    uint32_t start = HAL_GetTick();
    do
    {
        if (HAL_I2C_IsDeviceReady(&eeprom_i2c, EEPROM_DEVICE, 1U, 5U) == HAL_OK)
            return HAL_OK;
    } while ((uint32_t)(HAL_GetTick() - start) < 20U);
    return HAL_TIMEOUT;
}

 


static HAL_StatusTypeDef EEPROM_ReadRecord(uint8_t record[RECORD_SIZE])
{
    uint16_t offset;
    HAL_StatusTypeDef status;
    for (offset = 0U; offset < RECORD_SIZE; offset++)
    {
        status = HAL_I2C_Mem_Read(&eeprom_i2c, EEPROM_DEVICE,
                                  EEPROM_RECORD_ADDRESS + offset,
                                  I2C_MEMADD_SIZE_8BIT, &record[offset], 1U, 50U);
        if (status != HAL_OK) return status;
    }
    return HAL_OK;
}

 
static HAL_StatusTypeDef EEPROM_CheckStep(const char *step, HAL_StatusTypeDef status)
{
    if (status != HAL_OK)
    {
        UART_LogText(step);
        UART_LogCode(" status=", (uint32_t)status);
        UART_LogCode("I2C error=", HAL_I2C_GetError(&eeprom_i2c));
    }
    return status;
}

 





static HAL_StatusTypeDef EEPROM_SaveState(uint8_t state, uint16_t length, uint16_t file_crc)
{
    uint8_t record[RECORD_SIZE] = {0x45U, 0x50U, RECORD_VERSION, 0U};
    uint8_t check[RECORD_SIZE];
    uint16_t crc;
    uint32_t i;
    HAL_StatusTypeDef status;
    if (!eeprom_ready)
    {
        UART_LogText("EEPROM NOT INITIALIZED\r\n");
        return HAL_ERROR;
    }
    record[3] = state;
    record[4] = (uint8_t)length;
    record[5] = (uint8_t)~state;
    record[6] = (uint8_t)(length >> 8);
    record[8] = (uint8_t)file_crc;
    record[9] = (uint8_t)(file_crc >> 8);
    record[10] = (uint8_t)STORE_ADDRESS;
    record[11] = (uint8_t)(STORE_ADDRESS >> 8);
    record[12] = (uint8_t)(STORE_ADDRESS >> 16);
    record[13] = (uint8_t)(STORE_ADDRESS >> 24);
    crc = CRCUpdate(0xFFFFU, record, 14U);
    record[14] = (uint8_t)crc;
    record[15] = (uint8_t)(crc >> 8);
    for (i = 0U; i < RECORD_SIZE; i += 8U)
    {
        status = EEPROM_WaitReady();
        if (EEPROM_CheckStep("EEPROM BEFORE WRITE", status) != HAL_OK) return status;
        status = HAL_I2C_Mem_Write(&eeprom_i2c, EEPROM_DEVICE, EEPROM_RECORD_ADDRESS + i,
                                   I2C_MEMADD_SIZE_8BIT, &record[i], 8U, 50U);
        if (EEPROM_CheckStep("EEPROM WRITE", status) != HAL_OK) return status;
        status = EEPROM_WaitReady();
        if (EEPROM_CheckStep("EEPROM AFTER WRITE", status) != HAL_OK) return status;
    }
    status = EEPROM_ReadRecord(check);
    if (EEPROM_CheckStep("EEPROM VERIFY READ", status) != HAL_OK) return status;
    for (i = 0U; i < sizeof(record); i++)
    {
        if (record[i] != check[i])
        {
             
            UART_LogCode("EEPROM MISMATCH offset=", i);
            return HAL_ERROR;
        }
    }
    return HAL_OK;
}

 
static uint8_t RecordValid(const uint8_t record[RECORD_SIZE])
{
    uint16_t length = (uint16_t)((uint16_t)record[4] | ((uint16_t)record[6] << 8));
    uint16_t crc = CRCUpdate(0xFFFFU, record, 14U);
    return (uint8_t)(record[0] == 0x45U && record[1] == 0x50U && record[2] == RECORD_VERSION &&
        length != 0U && length <= FLASH_STORE_MAX_SIZE && record[5] == (uint8_t)~record[3] &&
        record[7] == 0U && record[10] == (uint8_t)STORE_ADDRESS &&
        record[11] == (uint8_t)(STORE_ADDRESS >> 8) && record[12] == (uint8_t)(STORE_ADDRESS >> 16) &&
        record[13] == (uint8_t)(STORE_ADDRESS >> 24) &&
        record[14] == (uint8_t)crc && record[15] == (uint8_t)(crc >> 8) &&
        record[3] >= RECORD_PENDING && record[3] <= RECORD_INSTALLING);
}

void FlashStore16_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    uint8_t record[RECORD_SIZE];
    eeprom_ready = 0U;
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_AFIO_REMAP_I2C1_DISABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_I2C1_FORCE_RESET();
    __HAL_RCC_I2C1_RELEASE_RESET();
     
    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &gpio);
    eeprom_i2c.Instance = I2C1;
    eeprom_i2c.Init.ClockSpeed = 100000U;
    eeprom_i2c.Init.DutyCycle = I2C_DUTYCYCLE_2;
    eeprom_i2c.Init.OwnAddress1 = 0U;
    eeprom_i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    eeprom_i2c.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    eeprom_i2c.Init.OwnAddress2 = 0U;
    eeprom_i2c.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    eeprom_i2c.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&eeprom_i2c) != HAL_OK || EEPROM_WaitReady() != HAL_OK)
    {
        UART_LogText("EEPROM OFFLINE: check wiring/address.\r\n");
        return;
    }
    eeprom_ready = 1U;
    if (EEPROM_ReadRecord(record) != HAL_OK)
    {
        UART_LogText("EEPROM READ FAIL\r\n");
        return;
    }
    if (record[0] == 0x45U && record[1] == 0x50U && record[2] < RECORD_VERSION)
    {
        UART_LogText("EEPROM: OLD FORMAT; send a file to create V3 record.\r\n");
        return;
    }
    if (!RecordValid(record))
    {
         
        UART_LogText("EEPROM: NO VALID RECORD\r\n");
        return;
    }
     

}

 

void FlashStore16_Abort(void)
{
    store_active = 0U;
}

 
uint8_t FlashStore16_Begin(uint16_t length, uint16_t file_crc)
{
    uint8_t id[3] = {0};
    store_active = 0U;
    if (length == 0U || length > FLASH_STORE_MAX_SIZE) return 6U;
    if (W25Q64_ReadJedecId(id) != HAL_OK || id[0] != 0xEFU ||
        id[1] != 0x40U || id[2] != 0x17U) return 1U;
     
    if (EEPROM_SaveState(RECORD_PENDING, length, file_crc) != HAL_OK) return 8U;
    store_length = length;
    store_crc = file_crc;
    store_written = 0U;
    store_active = 1U;
    return 0U;
}

 


uint8_t FlashStore16_Append(uint32_t offset, const uint8_t *data, uint16_t length)
{
    uint8_t readback[32];
    uint16_t part;
    uint16_t checked;
    uint16_t count;
    uint8_t error = 0U;
    if (!store_active || offset != store_written) error = 7U;
    else if (data == NULL || length == 0U || length > FILE_BLOCK_SIZE ||
             length > store_length - store_written) error = 6U;
    if (error != 0U) { store_active = 0U; return error; }
    while (length > 0U)
    {
         
        part = (uint16_t)(W25Q64_SECTOR_SIZE - store_written % W25Q64_SECTOR_SIZE);
        if (part > length) part = length;
        if (store_written % W25Q64_SECTOR_SIZE == 0U &&
            W25Q64_EraseSector(STORE_ADDRESS + store_written) != HAL_OK) { error = 2U; break; }
        if (W25Q64_Write(STORE_ADDRESS + store_written, data, part) != HAL_OK) { error = 3U; break; }
        for (checked = 0U; checked < part; checked = (uint16_t)(checked + count))
        {
            count = (uint16_t)(part - checked);
            if (count > sizeof(readback)) count = sizeof(readback);
            if (W25Q64_Read(STORE_ADDRESS + store_written + checked, readback, count) != HAL_OK)
            { error = 4U; break; }
            if (memcmp(&data[checked], readback, count) != 0) { error = 5U; break; }
        }
        if (error != 0U) break;
        store_written += part;
        data += part;
        length = (uint16_t)(length - part);
    }
    if (error != 0U) store_active = 0U;
    return error;
}

 

uint8_t FlashStore16_Finish(void)
{
    uint8_t readback[32];
    uint16_t crc = 0xFFFFU;
    uint16_t count;
    uint32_t offset;
    if (!store_active || store_written != store_length) { store_active = 0U; return 7U; }
    store_active = 0U;
     
    for (offset = 0U; offset < store_length; offset += count)
    {
        count = (uint16_t)(store_length - offset);
        if (count > sizeof(readback)) count = sizeof(readback);
        if (W25Q64_Read(STORE_ADDRESS + offset, readback, count) != HAL_OK) return 4U;
        crc = CRCUpdate(crc, readback, count);
    }
    if (crc != store_crc) return 10U;
    if (EEPROM_SaveState(RECORD_READY, store_length, store_crc) != HAL_OK) return 9U;
    return 0U;
}

#ifdef BOOT_INSTALLER
 
#define BOOT_APP_ADDRESS 0x08004000UL
#define BOOT_APP_END     0x08010000UL
#if FLASH_PAGE_SIZE != 0x400U
#error This installer requires STM32F103 medium-density 1KB pages
#endif
static uint8_t install_buffer[128];

static uint32_t ReadU32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

 


static uint8_t ImageVectorValid(const uint8_t *image, uint16_t length)
{
    uint32_t stack;
    uint32_t reset;
    uint32_t code;
    if (length < 8U) return 0U;
    stack = ReadU32(image);
    reset = ReadU32(image + 4U);
    code = reset & ~1UL;
    return (uint8_t)(stack > 0x20000000UL && stack <= 0x20005000UL && (stack & 7U) == 0U &&
        (reset & 1U) != 0U && code >= BOOT_APP_ADDRESS + 8U && code + 2U <= BOOT_APP_ADDRESS + length);
}

static uint8_t InternalImageValid(uint16_t length, uint16_t expected_crc)
{
    const uint8_t *image = (const uint8_t *)BOOT_APP_ADDRESS;
    return (uint8_t)(ImageVectorValid(image, length) && CRCUpdate(0xFFFFU, image, length) == expected_crc);
}

 





uint8_t FlashStore16_BootInstall(void)
{
    uint8_t record[RECORD_SIZE];
    uint8_t id[3];
    uint8_t result = 0U;
    uint16_t length;
    uint16_t expected_crc;
    uint16_t crc = 0xFFFFU;
    uint16_t count;
    uint16_t halfword;
    uint16_t i;
    uint32_t offset;
    uint32_t page_error = 0xFFFFFFFFUL;
    FLASH_EraseInitTypeDef erase = {0};
    if (!eeprom_ready || EEPROM_ReadRecord(record) != HAL_OK || !RecordValid(record)) return 20U;
    if (record[3] == RECORD_PENDING) return 21U;
    length = (uint16_t)((uint16_t)record[4] | ((uint16_t)record[6] << 8));
    expected_crc = (uint16_t)((uint16_t)record[8] | ((uint16_t)record[9] << 8));
    if (length < 8U || length > BOOT_APP_END - BOOT_APP_ADDRESS) return 22U;
    if (record[3] == RECORD_INSTALLED && InternalImageValid(length, expected_crc))
    {
        return 0U;
    }
     
    if (W25Q64_ReadJedecId(id) != HAL_OK || id[0] != 0xEFU || id[1] != 0x40U || id[2] != 0x17U) return 1U;
    for (offset = 0U; offset < length; offset += count)
    {
        count = (uint16_t)(length - offset);
        if (count > sizeof(install_buffer)) count = sizeof(install_buffer);
        if (W25Q64_Read(STORE_ADDRESS + offset, install_buffer, count) != HAL_OK) return 4U;
        if (offset == 0U && !ImageVectorValid(install_buffer, length)) return 22U;
        crc = CRCUpdate(crc, install_buffer, count);
    }
    if (crc != expected_crc) return 10U;
     
    if (EEPROM_SaveState(RECORD_INSTALLING, length, expected_crc) != HAL_OK) return 23U;
    UART_LogText("BOOT: INSTALLING APP\r\n");
    if (HAL_FLASH_Unlock() != HAL_OK) return 24U;
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = BOOT_APP_ADDRESS;
    erase.NbPages = (BOOT_APP_END - BOOT_APP_ADDRESS) / FLASH_PAGE_SIZE;
     
    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK) { result = 25U; goto lock_flash; }
    for (offset = 0U; offset < length; offset += count)
    {
        count = (uint16_t)(length - offset);
        if (count > sizeof(install_buffer)) count = sizeof(install_buffer);
        if (W25Q64_Read(STORE_ADDRESS + offset, install_buffer, count) != HAL_OK)
        { result = 4U; goto lock_flash; }
        for (i = 0U; i < count; i += 2U)
        {
            halfword = install_buffer[i];
            if (i + 1U < count) halfword |= (uint16_t)((uint16_t)install_buffer[i + 1U] << 8);
            else halfword |= 0xFF00U;  
            if (BOOT_APP_ADDRESS + offset + i + 2U > BOOT_APP_END)
            { result = 22U; goto lock_flash; }
            if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, BOOT_APP_ADDRESS + offset + i, halfword) != HAL_OK)
            { result = 26U; goto lock_flash; }
        }
    }
lock_flash:
    if (HAL_FLASH_Lock() != HAL_OK && result == 0U) result = 24U;
    if (result != 0U) return result;
    if (!InternalImageValid(length, expected_crc)) return 27U;
     
    if (EEPROM_SaveState(RECORD_INSTALLED, length, expected_crc) != HAL_OK) return 28U;
    UART_LogText("BOOT: INSTALL PASS\r\n");
    return 0U;
}
#endif
