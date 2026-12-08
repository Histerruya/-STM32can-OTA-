 
/**
  ******************************************************************************
  * @file    usart.c
  * @brief   This file provides code for the configuration
  *          of the USART instances.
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
 
 
#include "usart.h"

 

 

UART_HandleTypeDef huart1;

 

void MX_USART1_UART_Init(void)
{

   

   

   

   
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
   

   

}

void HAL_UART_MspInit(UART_HandleTypeDef* uartHandle)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(uartHandle->Instance==USART1)
  {
   

   
     
    __HAL_RCC_USART1_CLK_ENABLE();

    __HAL_RCC_GPIOA_CLK_ENABLE();
     



    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

   

   
  }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef* uartHandle)
{

  if(uartHandle->Instance==USART1)
  {
   

   
     
    __HAL_RCC_USART1_CLK_DISABLE();

     



    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9|GPIO_PIN_10);

   

   
  }
}

 


 
void UART_LogText(const char *text)
{
    uint16_t length = 0U;
    while (text[length] != '\0') length++;
    if (length != 0U) (void)HAL_UART_Transmit(&huart1, (const uint8_t *)text, length, 100U);
}

 
void UART_LogCode(const char *text, uint32_t code)
{
    static const char digits[] = "0123456789ABCDEF";
    uint8_t output[12];
    uint32_t i;
    UART_LogText(text);
    output[0] = '0'; output[1] = 'x';
    for (i = 0U; i < 8U; i++) output[2U + i] = digits[(code >> (28U - 4U * i)) & 0xFU];
    output[10] = '\r'; output[11] = '\n';
    (void)HAL_UART_Transmit(&huart1, output, sizeof(output), 100U);
}

 

