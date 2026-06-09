#include "app_modbus.h"

#include "main.h"
#include "cmsis_os.h"

#include <stdbool.h>

#define APP_MODBUS_SLAVE_ID                    1U
#define APP_MODBUS_HOLDING_REG_COUNT           100U
#define APP_MODBUS_MAX_FRAME_SIZE              256U
#define APP_MODBUS_FRAME_GAP_MS                4U
#define APP_MODBUS_UART_TIMEOUT_MS             100U
#define APP_MODBUS_RX_RING_SIZE                256U

#define APP_MODBUS_FC_READ_HOLDING_REGISTERS   0x03U
#define APP_MODBUS_FC_WRITE_SINGLE_REGISTER    0x06U

#define APP_MODBUS_EX_ILLEGAL_FUNCTION         0x01U
#define APP_MODBUS_EX_ILLEGAL_DATA_ADDRESS     0x02U
#define APP_MODBUS_EX_ILLEGAL_DATA_VALUE       0x03U

static uint16_t holdingRegisters[APP_MODBUS_HOLDING_REG_COUNT];
static uint8_t rxFrame[APP_MODBUS_MAX_FRAME_SIZE];
static uint8_t txFrame[APP_MODBUS_MAX_FRAME_SIZE];
static uint8_t rxRing[APP_MODBUS_RX_RING_SIZE];
static uint8_t uartRxByte;
static volatile uint16_t rxHead;
static volatile uint16_t rxTail;

static void App_Modbus_InitRegisters(void);
static UART_HandleTypeDef *App_ModbusUart(void);
static void App_Modbus_StartUartRx(void);
static void App_Modbus_RingPushFromIsr(uint8_t byte);
static bool App_Modbus_RingPop(uint8_t *byte);
static uint16_t App_Modbus_ReadFrame(uint8_t *buffer, uint16_t capacity);
static uint16_t App_Modbus_Crc16(const uint8_t *data, uint16_t length);
static bool App_Modbus_CrcIsValid(const uint8_t *frame, uint16_t length);
static uint16_t App_Modbus_AppendCrc(uint8_t *frame, uint16_t length);
static void App_Modbus_SendFrame(uint8_t *frame, uint16_t length);
static void App_Modbus_SendException(uint8_t slaveId, uint8_t functionCode, uint8_t exceptionCode);
static void App_Modbus_HandleFrame(const uint8_t *frame, uint16_t length);
static void App_Modbus_HandleReadHoldingRegisters(const uint8_t *frame, uint16_t length);
static void App_Modbus_HandleWriteSingleRegister(const uint8_t *frame, uint16_t length);

void App_ModbusTask(void *argument)
{
  (void)argument;

  App_Modbus_InitRegisters();
  App_Modbus_StartUartRx();

  for (;;)
  {
    uint16_t frameLength = App_Modbus_ReadFrame(rxFrame, sizeof(rxFrame));

    if (frameLength > 0U)
    {
      App_Modbus_HandleFrame(rxFrame, frameLength);
    }
  }
}

uint16_t App_Modbus_GetHoldingRegister(uint16_t index)
{
  if (index >= APP_MODBUS_HOLDING_REG_COUNT)
  {
    return 0U;
  }

  return holdingRegisters[index];
}

void App_Modbus_SetHoldingRegister(uint16_t index, uint16_t value)
{
  if (index < APP_MODBUS_HOLDING_REG_COUNT)
  {
    holdingRegisters[index] = value;
  }
}

__weak void App_Modbus_OnHoldingRegisterWritten(uint16_t index, uint16_t value)
{
  (void)index;
  (void)value;
}

static void App_Modbus_InitRegisters(void)
{
  for (uint16_t i = 0U; i < APP_MODBUS_HOLDING_REG_COUNT; i++)
  {
    holdingRegisters[i] = 0U;
  }

  holdingRegisters[0] = 0x1234U;
  holdingRegisters[1] = 0x5678U;
}

static UART_HandleTypeDef *App_ModbusUart(void)
{
  return &hcom_uart[COM1];
}

static void App_Modbus_StartUartRx(void)
{
  UART_HandleTypeDef *uart = App_ModbusUart();

  rxHead = 0U;
  rxTail = 0U;

  HAL_NVIC_SetPriority(LPUART1_IRQn, 5U, 0U);
  HAL_NVIC_EnableIRQ(LPUART1_IRQn);

  (void)HAL_UART_Receive_IT(uart, &uartRxByte, 1U);
}

static void App_Modbus_RingPushFromIsr(uint8_t byte)
{
  uint16_t nextHead = (uint16_t)((rxHead + 1U) % APP_MODBUS_RX_RING_SIZE);

  if (nextHead != rxTail)
  {
    rxRing[rxHead] = byte;
    rxHead = nextHead;
  }
}

static bool App_Modbus_RingPop(uint8_t *byte)
{
  bool hasByte = false;
  uint32_t primask = __get_PRIMASK();

  __disable_irq();

  if (rxTail != rxHead)
  {
    *byte = rxRing[rxTail];
    rxTail = (uint16_t)((rxTail + 1U) % APP_MODBUS_RX_RING_SIZE);
    hasByte = true;
  }

  if (primask == 0U)
  {
    __enable_irq();
  }

  return hasByte;
}

static uint16_t App_Modbus_ReadFrame(uint8_t *buffer, uint16_t capacity)
{
  uint8_t byte = 0U;
  uint16_t length = 0U;
  uint32_t idleMs = 0U;

  while (!App_Modbus_RingPop(&byte))
  {
    osDelay(1U);
  }

  buffer[length++] = byte;

  while (length < capacity)
  {
    if (App_Modbus_RingPop(&byte))
    {
      buffer[length++] = byte;
      idleMs = 0U;
    }
    else
    {
      osDelay(1U);
      idleMs++;

      if (idleMs >= APP_MODBUS_FRAME_GAP_MS)
      {
        break;
      }
    }
  }

  return length;
}

static uint16_t App_Modbus_Crc16(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0xFFFFU;

  for (uint16_t i = 0U; i < length; i++)
  {
    crc ^= data[i];

    for (uint8_t bit = 0U; bit < 8U; bit++)
    {
      if ((crc & 0x0001U) != 0U)
      {
        crc = (uint16_t)((crc >> 1U) ^ 0xA001U);
      }
      else
      {
        crc >>= 1U;
      }
    }
  }

  return crc;
}

static bool App_Modbus_CrcIsValid(const uint8_t *frame, uint16_t length)
{
  uint16_t expectedCrc = 0U;
  uint16_t actualCrc = 0U;

  if (length < 4U)
  {
    return false;
  }

  expectedCrc = App_Modbus_Crc16(frame, (uint16_t)(length - 2U));
  actualCrc = (uint16_t)frame[length - 2U] |
              (uint16_t)((uint16_t)frame[length - 1U] << 8U);

  return expectedCrc == actualCrc;
}

static uint16_t App_Modbus_AppendCrc(uint8_t *frame, uint16_t length)
{
  uint16_t crc = App_Modbus_Crc16(frame, length);

  frame[length++] = (uint8_t)(crc & 0x00FFU);
  frame[length++] = (uint8_t)((crc >> 8U) & 0x00FFU);

  return length;
}

static void App_Modbus_SendFrame(uint8_t *frame, uint16_t length)
{
  (void)HAL_UART_Transmit(App_ModbusUart(), frame, length, APP_MODBUS_UART_TIMEOUT_MS);
}

static void App_Modbus_SendException(uint8_t slaveId, uint8_t functionCode, uint8_t exceptionCode)
{
  uint16_t length = 0U;

  txFrame[0] = slaveId;
  txFrame[1] = (uint8_t)(functionCode | 0x80U);
  txFrame[2] = exceptionCode;

  length = App_Modbus_AppendCrc(txFrame, 3U);
  App_Modbus_SendFrame(txFrame, length);
}

static void App_Modbus_HandleFrame(const uint8_t *frame, uint16_t length)
{
  uint8_t slaveId = 0U;
  uint8_t functionCode = 0U;

  if (length < 4U)
  {
    return;
  }

  slaveId = frame[0];
  functionCode = frame[1];

  if (slaveId != APP_MODBUS_SLAVE_ID)
  {
    return;
  }

  if (!App_Modbus_CrcIsValid(frame, length))
  {
    return;
  }

  switch (functionCode)
  {
    case APP_MODBUS_FC_READ_HOLDING_REGISTERS:
      App_Modbus_HandleReadHoldingRegisters(frame, length);
      break;

    case APP_MODBUS_FC_WRITE_SINGLE_REGISTER:
      App_Modbus_HandleWriteSingleRegister(frame, length);
      break;

    default:
      App_Modbus_SendException(slaveId, functionCode, APP_MODBUS_EX_ILLEGAL_FUNCTION);
      break;
  }
}

static void App_Modbus_HandleReadHoldingRegisters(const uint8_t *frame, uint16_t length)
{
  uint16_t startAddress = 0U;
  uint16_t quantity = 0U;
  uint16_t responseLength = 0U;

  if (length != 8U)
  {
    App_Modbus_SendException(frame[0], frame[1], APP_MODBUS_EX_ILLEGAL_DATA_VALUE);
    return;
  }

  startAddress = (uint16_t)(((uint16_t)frame[2] << 8U) | frame[3]);
  quantity = (uint16_t)(((uint16_t)frame[4] << 8U) | frame[5]);

  if ((quantity == 0U) ||
      (quantity > APP_MODBUS_HOLDING_REG_COUNT) ||
      ((3U + (quantity * 2U) + 2U) > APP_MODBUS_MAX_FRAME_SIZE))
  {
    App_Modbus_SendException(frame[0], frame[1], APP_MODBUS_EX_ILLEGAL_DATA_VALUE);
    return;
  }

  if ((startAddress >= APP_MODBUS_HOLDING_REG_COUNT) ||
      (quantity > (APP_MODBUS_HOLDING_REG_COUNT - startAddress)))
  {
    App_Modbus_SendException(frame[0], frame[1], APP_MODBUS_EX_ILLEGAL_DATA_ADDRESS);
    return;
  }

  txFrame[0] = frame[0];
  txFrame[1] = APP_MODBUS_FC_READ_HOLDING_REGISTERS;
  txFrame[2] = (uint8_t)(quantity * 2U);
  responseLength = 3U;

  for (uint16_t i = 0U; i < quantity; i++)
  {
    uint16_t regValue = holdingRegisters[startAddress + i];

    txFrame[responseLength++] = (uint8_t)((regValue >> 8U) & 0x00FFU);
    txFrame[responseLength++] = (uint8_t)(regValue & 0x00FFU);
  }

  responseLength = App_Modbus_AppendCrc(txFrame, responseLength);
  App_Modbus_SendFrame(txFrame, responseLength);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if ((huart != NULL) && (huart->Instance == LPUART1))
  {
    App_Modbus_RingPushFromIsr(uartRxByte);
    (void)HAL_UART_Receive_IT(huart, &uartRxByte, 1U);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if ((huart != NULL) && (huart->Instance == LPUART1))
  {
    (void)HAL_UART_Receive_IT(huart, &uartRxByte, 1U);
  }
}

static void App_Modbus_HandleWriteSingleRegister(const uint8_t *frame, uint16_t length)
{
  uint16_t registerAddress = 0U;
  uint16_t registerValue = 0U;
  uint16_t responseLength = 0U;

  if (length != 8U)
  {
    App_Modbus_SendException(frame[0], frame[1], APP_MODBUS_EX_ILLEGAL_DATA_VALUE);
    return;
  }

  registerAddress = (uint16_t)(((uint16_t)frame[2] << 8U) | frame[3]);
  registerValue = (uint16_t)(((uint16_t)frame[4] << 8U) | frame[5]);

  if (registerAddress >= APP_MODBUS_HOLDING_REG_COUNT)
  {
    App_Modbus_SendException(frame[0], frame[1], APP_MODBUS_EX_ILLEGAL_DATA_ADDRESS);
    return;
  }

  holdingRegisters[registerAddress] = registerValue;

  for (uint16_t i = 0U; i < 6U; i++)
  {
    txFrame[i] = frame[i];
  }

  responseLength = App_Modbus_AppendCrc(txFrame, 6U);
  App_Modbus_SendFrame(txFrame, responseLength);
  App_Modbus_OnHoldingRegisterWritten(registerAddress, registerValue);
}
