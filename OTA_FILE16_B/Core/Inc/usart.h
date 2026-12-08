 
/**
  ******************************************************************************
  * @file    usart.h
  * @brief   This file contains all the function prototypes for
  *          the usart.c file
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
 
 
#ifndef __USART_H__
#define __USART_H__

#ifdef __cplusplus
extern "C" {
#endif

 
#include "main.h"

 

 

extern UART_HandleTypeDef huart1;
extern DMA_HandleTypeDef hdma_usart1_rx;

 

 

void MX_USART1_UART_Init(void);

 

void UART_LogText(const char *text);
void UART_LogCode(const char *text, uint32_t code);
HAL_StatusTypeDef UART_StreamStart(void);
void UART_StreamStop(void);
uint32_t UART_StreamError(void);
HAL_StatusTypeDef UART_StreamRead(uint8_t *data, uint16_t length, uint32_t timeout_ms);
 

#ifdef __cplusplus
}
#endif

#endif  

