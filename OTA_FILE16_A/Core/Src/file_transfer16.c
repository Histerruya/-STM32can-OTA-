#include "file_transfer16.h"
#include "board_role.h"
#include "can_link.h"
#include "flash_store16.h"
#include "usart.h"
#include "main.h"
#include <string.h>

 





#define ID_START  0x200U
#define ID_DATA   0x201U
#define ID_ACK    0x202U
#define ID_RESULT 0x203U
#define ID_READY  0x204U
#define ID_ABORT  0x205U
#define PROTOCOL_VERSION 3U
#define DATA_SIZE 5U
#define TRANSFER_TIMEOUT 5000U
#define RECEIVE_IDLE_TIMEOUT 35000U
#define RESULT_LENGTH 6U
#define RESULT_ORDER 7U
#define RESULT_FILE_CRC 10U
#define RESULT_PROTOCOL 11U
 

static uint8_t ready;
static uint8_t token;
#if BOARD_IS_SENDER
 
static uint8_t block[FILE_BLOCK_SIZE + 2U];

static uint16_t FileCRC16(const uint8_t *data, uint32_t length)
{
    uint16_t crc = 0xFFFFU;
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

 



static HAL_StatusTypeDef WaitReply(uint32_t id, uint8_t expected_token,
                                   uint16_t sequence, uint8_t *result)
{
    CAN_RxHeaderTypeDef header;
    uint8_t data[8];
    uint32_t start = HAL_GetTick();
    HAL_StatusTypeDef status;
    do
    {
        if (UART_StreamError() != 0U) return HAL_ERROR;
        status = CAN_LinkReceive(&header, data);
        if (status != HAL_OK && status != HAL_BUSY) return status;
        if (status == HAL_OK && header.IDE == CAN_ID_STD &&
            header.RTR == CAN_RTR_DATA && header.DLC == 8U &&
            header.StdId == id && data[0] == expected_token)
        {
            if (id == ID_ACK &&
                ((uint16_t)data[2] | ((uint16_t)data[3] << 8)) != sequence) continue;
            *result = data[1];
            return HAL_OK;
        }
    } while ((uint32_t)(HAL_GetTick() - start) < TRANSFER_TIMEOUT);
    return HAL_TIMEOUT;
}

 

static uint8_t SenderRun(void)
{
    uint8_t package[16] = {'O', 'T', 'A', 'P'};
    uint8_t control[8] = {PROTOCOL_VERSION, 0U, 0U, 0U, 0U, 0U, 0U, 0U};
    uint8_t packet[8];
    uint8_t scratch[8];
    uint8_t result = 0U;
    uint8_t started = 0U;
    uint16_t length;
    uint16_t sequence = 0U;
    uint16_t chunk;
    uint16_t position;
    uint16_t count;
    uint16_t check;
    uint32_t offset;
    uint32_t start;
    CAN_RxHeaderTypeDef header;
    HAL_StatusTypeDef status;

     
    status = UART_StreamRead(&package[4], 12U, 30000U);
    if (status != HAL_OK) goto failed;
    length = (uint16_t)((uint16_t)package[6] | ((uint16_t)package[7] << 8));
    check = (uint16_t)((uint16_t)package[14] | ((uint16_t)package[15] << 8));
     
    if (package[4] != 1U || package[5] != 0U || length == 0U || length > FLASH_STORE_MAX_SIZE ||
        package[10] != 0x00U || package[11] != 0x40U || package[12] != 0x00U || package[13] != 0x08U ||
        FileCRC16(package, 14U) != check)
    { result = RESULT_PROTOCOL; goto failed; }
     
    start = HAL_GetTick();
    do
    {
        status = CAN_LinkReceive(&header, scratch);
        if (status == HAL_BUSY) break;
        if (status != HAL_OK || (uint32_t)(HAL_GetTick() - start) >= 100U) goto failed;
    } while (1);
     
    token++;
    control[1] = token;
    control[2] = package[6];
    control[3] = package[7];
    control[4] = package[8];
    control[5] = package[9];
     

    started = 1U;
    status = CAN_LinkSend(ID_START, control);
    if (status == HAL_OK) status = WaitReply(ID_READY, token, 0U, &result);
    if (status != HAL_OK || result != 0U) goto failed;
     
    for (offset = 0U; offset < length; offset += chunk)
    {
        chunk = (uint16_t)(length - offset);
        if (chunk > FILE_BLOCK_SIZE) chunk = FILE_BLOCK_SIZE;
         

        status = UART_StreamRead(block, (uint16_t)(chunk + 2U), 30000U);
        if (status != HAL_OK) goto failed;
        check = (uint16_t)((uint16_t)block[chunk] | ((uint16_t)block[chunk + 1U] << 8));
        if (FileCRC16(block, chunk) != check) { result = 12U; goto failed; }
         

        for (position = 0U; position < chunk; position = (uint16_t)(position + count))
        {
            count = (uint16_t)(chunk - position);
            if (count > DATA_SIZE) count = DATA_SIZE;
             
            memset(packet, 0, sizeof(packet));
            packet[0] = token;
            packet[1] = (uint8_t)sequence;
            packet[2] = (uint8_t)(sequence >> 8);
            memcpy(&packet[3], &block[position], count);
            status = CAN_LinkSend(ID_DATA, packet);
            if (status == HAL_OK) status = WaitReply(ID_ACK, token, sequence, &result);
            if (status != HAL_OK || result != 0U) goto failed;
            sequence++;
        }
    }
     
    status = WaitReply(ID_RESULT, token, 0U, &result);
    if (status != HAL_OK || result != 0U) goto failed;
    UART_LogText("B STAGED: release A PA0, reset A to install.\r\n");
    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
    return 1U;
failed:
    if (started)
    {
        memset(packet, 0, sizeof(packet));
        packet[0] = token;
        (void)CAN_LinkSend(ID_ABORT, packet);
    }
     
    UART_StreamStop();
     
    if (status != HAL_OK) UART_LogCode("B HAL FAIL=", (uint32_t)status);
    if (result != 0U) UART_LogCode("B RESULT=", result);
    if (UART_StreamError() != 0U) UART_LogCode("B UART ERROR=", UART_StreamError());
    UART_LogText("B FAIL: stop sending; reset B to retry.\r\n");
    return 0U;
}

#else
static uint8_t block[FILE_BLOCK_SIZE];
 
static uint8_t receiving;
static uint16_t file_length;
static uint16_t next_sequence;
static uint16_t received;
static uint16_t block_used;
static uint32_t last_tick;

static HAL_StatusTypeDef Reply(uint32_t id, uint8_t result, uint16_t sequence)
{
    uint8_t reply[8] = {0};
    reply[0] = token;
    reply[1] = result;
    reply[2] = (uint8_t)sequence;
    reply[3] = (uint8_t)(sequence >> 8);
    return CAN_LinkSend(id, reply);
}

 
static void ReceiverStep(void)
{
    CAN_RxHeaderTypeDef header;
    uint8_t data[8];
    uint8_t result;
    uint16_t sequence;
    uint16_t chunk;
    uint16_t expected_crc;
    HAL_StatusTypeDef status;
    if (receiving && (uint32_t)(HAL_GetTick() - last_tick) >= RECEIVE_IDLE_TIMEOUT)
    {
        receiving = 0U;
        FlashStore16_Abort();
        UART_LogText("A RX TIMEOUT: PENDING retained.\r\n");
        return;
    }
    status = CAN_LinkReceive(&header, data);
    if (status == HAL_BUSY) return;
    if (status != HAL_OK)
    {
        receiving = 0U;
        FlashStore16_Abort();
        UART_LogText("A CAN READ FAIL\r\n");
        return;
    }
    if (header.IDE != CAN_ID_STD || header.RTR != CAN_RTR_DATA || header.DLC != 8U) return;
    if (header.StdId == ID_START)
    {
         
        receiving = 0U;
        FlashStore16_Abort();
        token = data[1];
        if (data[0] != PROTOCOL_VERSION || data[6] != 0U || data[7] != 0U)
        { (void)Reply(ID_READY, RESULT_PROTOCOL, 0U); return; }
        file_length = (uint16_t)((uint16_t)data[2] | ((uint16_t)data[3] << 8));
        if (file_length == 0U || file_length > FLASH_STORE_MAX_SIZE)
        { (void)Reply(ID_READY, RESULT_LENGTH, 0U); return; }
        expected_crc = (uint16_t)((uint16_t)data[4] | ((uint16_t)data[5] << 8));
        result = FlashStore16_Begin(file_length, expected_crc);
        if (result == 0U)
        {
            received = 0U;
            block_used = 0U;
            next_sequence = 0U;
            last_tick = HAL_GetTick();
            receiving = 1U;
        }
        if (Reply(ID_READY, result, 0U) != HAL_OK)
        { receiving = 0U; FlashStore16_Abort(); }
        return;
    }
    if (header.StdId == ID_ABORT && data[0] == token)
    { receiving = 0U; FlashStore16_Abort(); return; }
    if (header.StdId != ID_DATA || !receiving || data[0] != token) return;
    sequence = (uint16_t)((uint16_t)data[1] | ((uint16_t)data[2] << 8));
    if (sequence != next_sequence)
    {
        receiving = 0U;
        FlashStore16_Abort();
        (void)Reply(ID_ACK, RESULT_ORDER, sequence);
        return;
    }
    chunk = (uint16_t)(file_length - received);
    if (chunk > DATA_SIZE) chunk = DATA_SIZE;
    memcpy(&block[block_used], &data[3], chunk);
    block_used = (uint16_t)(block_used + chunk);
    received = (uint16_t)(received + chunk);
    next_sequence++;
     
    if (block_used == FILE_BLOCK_SIZE || received == file_length)
    {
        result = FlashStore16_Append(received - block_used, block, block_used);
        if (result != 0U)
        {
            receiving = 0U;
            FlashStore16_Abort();
            (void)Reply(ID_ACK, result, sequence);
            return;
        }
        block_used = 0U;
    }
     

    last_tick = HAL_GetTick();
    if (Reply(ID_ACK, 0U, sequence) != HAL_OK)
    { receiving = 0U; FlashStore16_Abort(); return; }
    if (received < file_length) return;
    receiving = 0U;
    result = FlashStore16_Finish();
    status = Reply(ID_RESULT, result, sequence);
    if (status != HAL_OK) UART_LogCode("A RESULT REPLY FAIL=", (uint32_t)status);
    if (result == 0U)
    {
        UART_LogText("A STAGED: release PA0, reset A to install.\r\n");
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
    }
    else UART_LogCode("A STAGE FAIL; PENDING retained=", result);
}

#endif

void FileTransfer16_Init(void)
{
    HAL_StatusTypeDef status = CAN_LinkInit();
    ready = (status == HAL_OK);
    if (!ready) return;
#if BOARD_IS_SENDER
    status = UART_StreamStart();
    if (status != HAL_OK) { ready = 0U; UART_LogText("B DMA START FAIL\r\n"); return; }
    UART_LogText("B READY: send .ota (9600 8N1).\r\n");
#else
    UART_LogText("A READY: send .ota via B.\r\n");
#endif
}

 

void FileTransfer16_Step(void)
{
    if (!ready) return;
#if BOARD_IS_SENDER
    {
        static const uint8_t magic[4] = {'O', 'T', 'A', 'P'};
        static uint8_t matched;
        uint8_t byte;
        HAL_StatusTypeDef status = UART_StreamRead(&byte, 1U, 10U);
        if (status == HAL_TIMEOUT) return;
        if (status != HAL_OK)
        {
            ready = 0U;
            UART_StreamStop();
            UART_LogCode("B UART ERROR=", UART_StreamError());
            UART_LogText("B RX FAIL: stop sending and RESET B.\r\n");
            return;
        }
        if (byte == magic[matched]) matched++;
        else matched = (byte == magic[0]) ? 1U : 0U;
        if (matched == sizeof(magic))
        {
            matched = 0U;
            ready = SenderRun();
             
        }
    }
#else
    ReceiverStep();
#endif
}
