#ifndef CAN_LINK_H
#define CAN_LINK_H
#include "stm32f1xx_hal.h"
HAL_StatusTypeDef CAN_LinkInit(void);
HAL_StatusTypeDef CAN_LinkSend(uint32_t id, const uint8_t data[8]);
 
HAL_StatusTypeDef CAN_LinkReceive(CAN_RxHeaderTypeDef *header, uint8_t data[8]);
uint32_t CAN_LinkErrorStatus(void);
#endif
