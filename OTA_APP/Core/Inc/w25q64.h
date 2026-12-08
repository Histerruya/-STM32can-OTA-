#ifndef W25Q64_H
#define W25Q64_H

#include "stm32f1xx_hal.h"

 
HAL_StatusTypeDef W25Q64_ReadJedecId(uint8_t id[3]);

#define W25Q64_CAPACITY     0x00800000UL
#define W25Q64_SECTOR_SIZE  4096U
#define W25Q64_PAGE_SIZE    256U

 


HAL_StatusTypeDef W25Q64_Read(uint32_t address, uint8_t *data, uint16_t length);
 
HAL_StatusTypeDef W25Q64_EraseSector(uint32_t address);
 


HAL_StatusTypeDef W25Q64_ProgramPage(uint32_t address, const uint8_t *data,
                                    uint16_t length);

 


HAL_StatusTypeDef W25Q64_Write(uint32_t address, const uint8_t *data,
                             uint32_t length);

#endif
