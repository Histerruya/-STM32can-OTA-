#include "can_link.h"
#include "usart.h"

static CAN_HandleTypeDef can_handle;

static void CAN_PrintStage(const char *stage, HAL_StatusTypeDef status)
{
    if (status == HAL_OK) return;
    UART_LogText("CAN ");
    UART_LogText(stage);
    UART_LogCode(" FAIL status=", (uint32_t)status);
    UART_LogCode("CAN ESR=", CAN1->ESR);
}

HAL_StatusTypeDef CAN_LinkInit(void)
{
    GPIO_InitTypeDef gpio = {0};
    CAN_FilterTypeDef filter = {0};
    HAL_StatusTypeDef status;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_CAN1_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_11;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_12;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);

     
    can_handle.Instance = CAN1;
    can_handle.Init.Prescaler = 4U;
    can_handle.Init.Mode = CAN_MODE_NORMAL;
    can_handle.Init.SyncJumpWidth = CAN_SJW_1TQ;
    can_handle.Init.TimeSeg1 = CAN_BS1_13TQ;
    can_handle.Init.TimeSeg2 = CAN_BS2_4TQ;
    can_handle.Init.TimeTriggeredMode = DISABLE;
    can_handle.Init.AutoBusOff = ENABLE;
    can_handle.Init.AutoWakeUp = DISABLE;
    can_handle.Init.AutoRetransmission = ENABLE;
    can_handle.Init.ReceiveFifoLocked = DISABLE;
    can_handle.Init.TransmitFifoPriority = DISABLE;
    status = HAL_CAN_Init(&can_handle);
    CAN_PrintStage("INIT", status);
    if (status != HAL_OK) return status;

     

    filter.FilterBank = 0U;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterActivation = ENABLE;
    status = HAL_CAN_ConfigFilter(&can_handle, &filter);
    CAN_PrintStage("FILTER", status);
    if (status != HAL_OK) return status;
    status = HAL_CAN_Start(&can_handle);
    CAN_PrintStage("START", status);
    return status;
}

HAL_StatusTypeDef CAN_LinkSend(uint32_t id, const uint8_t data[8])
{
    CAN_TxHeaderTypeDef header = {0};
    uint32_t mailbox;
    uint32_t start;
    uint32_t shift;
    HAL_StatusTypeDef status;
    if (id > 0x7FFU || data == NULL) return HAL_ERROR;
    if (HAL_CAN_GetTxMailboxesFreeLevel(&can_handle) == 0U) return HAL_BUSY;
    header.StdId = id;
    header.IDE = CAN_ID_STD;
    header.RTR = CAN_RTR_DATA;
    header.DLC = 8U;
    status = HAL_CAN_AddTxMessage(&can_handle, &header, data, &mailbox);
    if (status != HAL_OK) return status;
    start = HAL_GetTick();
    while (HAL_CAN_IsTxMessagePending(&can_handle, mailbox) != 0U)
    {
        if ((uint32_t)(HAL_GetTick() - start) >= 100U)
        {
            (void)HAL_CAN_AbortTxRequest(&can_handle, mailbox);
            return HAL_TIMEOUT;
        }
    }
     

    shift = (mailbox == CAN_TX_MAILBOX0) ? 0U :
            ((mailbox == CAN_TX_MAILBOX1) ? 8U : 16U);
    return ((can_handle.Instance->TSR & (CAN_TSR_TXOK0 << shift)) != 0U)
           ? HAL_OK : HAL_ERROR;
}

 
HAL_StatusTypeDef CAN_LinkReceive(CAN_RxHeaderTypeDef *header, uint8_t data[8])
{
    if (header == NULL || data == NULL) return HAL_ERROR;
    if (HAL_CAN_GetRxFifoFillLevel(&can_handle, CAN_RX_FIFO0) == 0U) return HAL_BUSY;
    return HAL_CAN_GetRxMessage(&can_handle, CAN_RX_FIFO0, header, data);
}

uint32_t CAN_LinkErrorStatus(void)
{
    return can_handle.Instance->ESR;
}
