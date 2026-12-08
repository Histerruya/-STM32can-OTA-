#ifndef FLASH_STORE16_H
#define FLASH_STORE16_H
#include <stdint.h>
#define FLASH_STORE_MAX_SIZE 49152U
#define FLASH_STORE_ADDRESS 0x007F0000UL
#define FILE_BLOCK_SIZE 240U
 





void FlashStore16_Init(void);
uint8_t FlashStore16_Begin(uint16_t length, uint16_t file_crc);
uint8_t FlashStore16_Append(uint32_t offset, const uint8_t *data, uint16_t length);
uint8_t FlashStore16_Finish(void);
void FlashStore16_Abort(void);
#ifdef BOOT_INSTALLER
 
uint8_t FlashStore16_BootInstall(void);
#endif
#endif
