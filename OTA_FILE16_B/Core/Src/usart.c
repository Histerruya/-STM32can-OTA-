 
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
DMA_HandleTypeDef hdma_usart1_rx;
 


#define UART_RING_SIZE 8192U
static volatile uint8_t rx_ring[UART_RING_SIZE];
static volatile uint32_t rx_wraps;
static volatile uint32_t rx_fault;
static uint32_t rx_consumed;
static uint8_t rx_running;

 

void MX_USART1_UART_Init(void)
{

   

   

   

   
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 9600;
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

   
     
    __HAL_RCC_DMA1_CLK_ENABLE();
    hdma_usart1_rx.Instance = DMA1_Channel5;
    hdma_usart1_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_usart1_rx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_rx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_rx.Init.Mode = DMA_CIRCULAR;
    hdma_usart1_rx.Init.Priority = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&hdma_usart1_rx) != HAL_OK) Error_Handler();
    __HAL_LINKDMA(uartHandle, hdmarx, hdma_usart1_rx);
    HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);
    HAL_NVIC_SetPriority(USART1_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(USART1_IRQn);

   
  }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef* uartHandle)
{

  if(uartHandle->Instance==USART1)
  {
   

   
     
    __HAL_RCC_USART1_CLK_DISABLE();

     



    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9|GPIO_PIN_10);

   
    HAL_NVIC_DisableIRQ(DMA1_Channel5_IRQn);
    HAL_NVIC_DisableIRQ(USART1_IRQn);
    (void)HAL_DMA_DeInit(uartHandle->hdmarx);

   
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

 
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart1) rx_wraps++;
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart1) rx_fault |= huart->ErrorCode | 0x00020000UL;
}

 

static uint32_t UART_StreamProduced(void)
{
    uint32_t mask = __get_PRIMASK();
    uint32_t wraps;
    uint32_t remaining;
    uint32_t position;
    __disable_irq();
    wraps = rx_wraps;
    remaining = __HAL_DMA_GET_COUNTER(&hdma_usart1_rx);
    if (__HAL_DMA_GET_FLAG(&hdma_usart1_rx, DMA_FLAG_TC5) != RESET)
    {
        wraps++;
        remaining = __HAL_DMA_GET_COUNTER(&hdma_usart1_rx);
         
        position = (UART_RING_SIZE - remaining) % UART_RING_SIZE;
    }
    else position = UART_RING_SIZE - remaining;
    __DMB();
    __set_PRIMASK(mask);
     
    return wraps * UART_RING_SIZE + position;
}

 
HAL_StatusTypeDef UART_StreamStart(void)
{
    HAL_StatusTypeDef status;
    (void)HAL_UART_DMAStop(&huart1);
    rx_running = 0U;
    rx_wraps = 0U;
    rx_consumed = 0U;
    rx_fault = 0U;
    __HAL_DMA_CLEAR_FLAG(&hdma_usart1_rx, DMA_FLAG_GL5);
    HAL_NVIC_ClearPendingIRQ(DMA1_Channel5_IRQn);
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    status = HAL_UART_Receive_DMA(&huart1, (uint8_t *)rx_ring, UART_RING_SIZE);
    if (status == HAL_OK)
    {
        __HAL_DMA_DISABLE_IT(&hdma_usart1_rx, DMA_IT_HT);
        rx_running = 1U;
    }
    return status;
}

void UART_StreamStop(void)
{
    (void)HAL_UART_DMAStop(&huart1);
    rx_running = 0U;
}

uint32_t UART_StreamError(void)
{
    if (rx_running && (uint32_t)(UART_StreamProduced() - rx_consumed) >= UART_RING_SIZE)
        rx_fault |= 0x00010000UL;  
    return rx_fault;
}

 


HAL_StatusTypeDef UART_StreamRead(uint8_t *data, uint16_t length, uint32_t timeout_ms)
{
    uint16_t used = 0U;
    uint32_t start = HAL_GetTick();
    uint32_t produced;
    if (data == NULL || length == 0U || !rx_running) return HAL_ERROR;
    while (used < length)
    {
        if (UART_StreamError() != 0U) return HAL_ERROR;
        produced = UART_StreamProduced();  
        if (produced != rx_consumed)
        {
             
            data[used] = rx_ring[rx_consumed % UART_RING_SIZE];
             
            if (UART_StreamError() != 0U) return HAL_ERROR;
            rx_consumed++;
            used++;
        }
        else if ((uint32_t)(HAL_GetTick() - start) >= timeout_ms) return HAL_TIMEOUT;
    }
    return HAL_OK;
}

 

