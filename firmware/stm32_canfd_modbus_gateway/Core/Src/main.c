/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "app_modbus.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef struct
{
  uint32_t id;
  uint32_t dlc;
  uint8_t data[64];
} FdcanRxMessage_t;

typedef struct
{
  uint32_t id;
  uint32_t dlc;
  uint8_t data[64];
} CanTxCommand_t;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define APP_CAN_PERIODIC_TX_ENABLED 0U
#define APP_CAN_ID_PHASE1_ECHO       0x200U
#define APP_CAN_ID_MODBUS_CMD        0x300U
#define APP_CAN_ID_MODBUS_PARAM      0x301U

#define APP_CAN_ID_STATUS            0x100U
#define APP_CAN_ID_MEASURE           0x101U

#define APP_MODBUS_REG_STATUS_BASE   0U
#define APP_MODBUS_REG_MEASURE_BASE  4U
#define APP_MODBUS_REG_CMD           19U
#define APP_MODBUS_REG_PARAM         20U

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

COM_InitTypeDef BspCOMInit;
FDCAN_HandleTypeDef hfdcan1;

/* Definitions for heartbeatTask */
osThreadId_t heartbeatTaskHandle;
const osThreadAttr_t heartbeatTask_attributes = {
  .name = "heartbeatTask",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 128 * 4
};
/* Definitions for canTxTask */
osThreadId_t canTxTaskHandle;
const osThreadAttr_t canTxTask_attributes = {
  .name = "canTxTask",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 256 * 4
};
/* Definitions for canRxTask */
osThreadId_t canRxTaskHandle;
const osThreadAttr_t canRxTask_attributes = {
  .name = "canRxTask",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 384 * 4
};
/* Definitions for fdcanRxQueue */
osMessageQueueId_t fdcanRxQueueHandle;
const osMessageQueueAttr_t fdcanRxQueue_attributes = {
  .name = "fdcanRxQueue"
};
/* Definitions for uartMutex */
osMutexId_t uartMutexHandle;
const osMutexAttr_t uartMutex_attributes = {
  .name = "uartMutex"
};
/* USER CODE BEGIN PV */
#if APP_CAN_PERIODIC_TX_ENABLED
static uint32_t txCounter = 0U;
#endif

static osThreadId_t modbusTaskHandle;
static const osThreadAttr_t modbusTask_attributes = {
  .name = "modbusTask",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 512 * 4
};

static osMessageQueueId_t canTxQueueHandle;
static const osMessageQueueAttr_t canTxQueue_attributes = {
  .name = "canTxQueue"
};

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_FDCAN1_Init(void);
void HeartBeatTask(void *argument);
void CanTxTask(void *argument);
void CanRxTask(void *argument);

/* USER CODE BEGIN PFP */
static void App_FDCAN_Start(void);
static uint32_t App_FDCAN_DlcToBytes(uint32_t dlc);
static HAL_StatusTypeDef App_FDCAN_Send(uint32_t id, uint32_t dlc, const uint8_t *data);
static void App_Gateway_QueueCanTx(uint32_t id, uint32_t dlc, const uint8_t *data);
static void App_Gateway_UpdateRegistersFromCan(const FdcanRxMessage_t *msg);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_FDCAN1_Init();
  /* USER CODE BEGIN 2 */

  /* USER CODE END 2 */

  /* Init scheduler */
  osKernelInitialize();
  /* Create the mutex(es) */
  /* creation of uartMutex */
  uartMutexHandle = osMutexNew(&uartMutex_attributes);

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of fdcanRxQueue */
  fdcanRxQueueHandle = osMessageQueueNew (8, sizeof(FdcanRxMessage_t), &fdcanRxQueue_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  canTxQueueHandle = osMessageQueueNew(8, sizeof(CanTxCommand_t), &canTxQueue_attributes);
  if (canTxQueueHandle == NULL)
  {
    Error_Handler();
  }
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of heartbeatTask */
  heartbeatTaskHandle = osThreadNew(HeartBeatTask, NULL, &heartbeatTask_attributes);

  /* creation of canTxTask */
  canTxTaskHandle = osThreadNew(CanTxTask, NULL, &canTxTask_attributes);

  /* creation of canRxTask */
  canRxTaskHandle = osThreadNew(CanRxTask, NULL, &canRxTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  modbusTaskHandle = osThreadNew(App_ModbusTask, NULL, &modbusTask_attributes);
  if (modbusTaskHandle == NULL)
  {
    Error_Handler();
  }
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  App_FDCAN_Start();
  /* USER CODE END RTOS_EVENTS */

  /* Initialize led */
  BSP_LED_Init(LED_GREEN);

  /* Initialize USER push-button, will be used to trigger an interrupt each time it's pressed.*/
  BSP_PB_Init(BUTTON_USER, BUTTON_MODE_EXTI);

  /* Initialize COM1 port (115200, 8 bits (7-bit data + 1 stop bit), no parity */
  BspCOMInit.BaudRate   = 115200;
  BspCOMInit.WordLength = COM_WORDLENGTH_8B;
  BspCOMInit.StopBits   = COM_STOPBITS_1;
  BspCOMInit.Parity     = COM_PARITY_NONE;
  BspCOMInit.HwFlowCtl  = COM_HWCONTROL_NONE;
  if (BSP_COM_Init(COM1, &BspCOMInit) != BSP_ERROR_NONE)
  {
    Error_Handler();
  }

  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {

    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV4;
  RCC_OscInitStruct.PLL.PLLN = 85;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief FDCAN1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_FDCAN1_Init(void)
{

  /* USER CODE BEGIN FDCAN1_Init 0 */

  /* USER CODE END FDCAN1_Init 0 */

  /* USER CODE BEGIN FDCAN1_Init 1 */

  /* USER CODE END FDCAN1_Init 1 */
  hfdcan1.Instance = FDCAN1;
  hfdcan1.Init.ClockDivider = FDCAN_CLOCK_DIV1;
  hfdcan1.Init.FrameFormat = FDCAN_FRAME_FD_BRS;
  hfdcan1.Init.Mode = FDCAN_MODE_NORMAL;
  hfdcan1.Init.AutoRetransmission = DISABLE;
  hfdcan1.Init.TransmitPause = DISABLE;
  hfdcan1.Init.ProtocolException = DISABLE;
  hfdcan1.Init.NominalPrescaler = 10;
  hfdcan1.Init.NominalSyncJumpWidth = 6;
  hfdcan1.Init.NominalTimeSeg1 = 27;
  hfdcan1.Init.NominalTimeSeg2 = 6;
  hfdcan1.Init.DataPrescaler = 5;
  hfdcan1.Init.DataSyncJumpWidth = 3;
  hfdcan1.Init.DataTimeSeg1 = 13;
  hfdcan1.Init.DataTimeSeg2 = 3;
  hfdcan1.Init.StdFiltersNbr = 1;
  hfdcan1.Init.ExtFiltersNbr = 0;
  hfdcan1.Init.TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION;
  if (HAL_FDCAN_Init(&hfdcan1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN FDCAN1_Init 2 */

  /* USER CODE END FDCAN1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
static void App_FDCAN_Start(void)
{
  FDCAN_FilterTypeDef filter = {0};

  filter.IdType = FDCAN_STANDARD_ID;
  filter.FilterIndex = 0;
  filter.FilterType = FDCAN_FILTER_MASK;
  filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
  filter.FilterID1 = 0x100;
  filter.FilterID2 = 0x700;

  if (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_FDCAN_ConfigGlobalFilter(&hfdcan1,
                                   FDCAN_REJECT,
                                   FDCAN_REJECT,
                                   FDCAN_FILTER_REMOTE,
                                   FDCAN_FILTER_REMOTE) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_FDCAN_Start(&hfdcan1) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_FDCAN_ActivateNotification(&hfdcan1,
                                      FDCAN_IT_RX_FIFO0_NEW_MESSAGE,
                                      0U) != HAL_OK)
  {
    Error_Handler();
  }
}

static uint32_t App_FDCAN_DlcToBytes(uint32_t dlc)
{
  switch (dlc)
  {
    case FDCAN_DLC_BYTES_0:  return 0U;
    case FDCAN_DLC_BYTES_1:  return 1U;
    case FDCAN_DLC_BYTES_2:  return 2U;
    case FDCAN_DLC_BYTES_3:  return 3U;
    case FDCAN_DLC_BYTES_4:  return 4U;
    case FDCAN_DLC_BYTES_5:  return 5U;
    case FDCAN_DLC_BYTES_6:  return 6U;
    case FDCAN_DLC_BYTES_7:  return 7U;
    case FDCAN_DLC_BYTES_8:  return 8U;
    case FDCAN_DLC_BYTES_12: return 12U;
    case FDCAN_DLC_BYTES_16: return 16U;
    case FDCAN_DLC_BYTES_20: return 20U;
    case FDCAN_DLC_BYTES_24: return 24U;
    case FDCAN_DLC_BYTES_32: return 32U;
    case FDCAN_DLC_BYTES_48: return 48U;
    case FDCAN_DLC_BYTES_64: return 64U;
    default: return 0U;
  }
}

static HAL_StatusTypeDef App_FDCAN_Send(uint32_t id, uint32_t dlc, const uint8_t *data)
{
  FDCAN_TxHeaderTypeDef txHeader = {0};

  txHeader.Identifier = id;
  txHeader.IdType = FDCAN_STANDARD_ID;
  txHeader.TxFrameType = FDCAN_DATA_FRAME;
  txHeader.DataLength = dlc;
  txHeader.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  txHeader.BitRateSwitch = FDCAN_BRS_ON;
  txHeader.FDFormat = FDCAN_FD_CAN;
  txHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  txHeader.MessageMarker = 0U;

  if (HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1) == 0U)
  {
    return HAL_BUSY;
  }

  return HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &txHeader, data);
}

static void App_Gateway_QueueCanTx(uint32_t id, uint32_t dlc, const uint8_t *data)
{
  CanTxCommand_t cmd = {0};
  uint32_t len = App_FDCAN_DlcToBytes(dlc);

  cmd.id = id;
  cmd.dlc = dlc;

  if (len > sizeof(cmd.data))
  {
    len = sizeof(cmd.data);
  }

  for (uint32_t i = 0U; i < len; i++)
  {
    cmd.data[i] = data[i];
  }

  if (canTxQueueHandle != NULL)
  {
    (void)osMessageQueuePut(canTxQueueHandle, &cmd, 0U, 0U);
  }
}

static void App_Gateway_UpdateRegistersFromCan(const FdcanRxMessage_t *msg)
{
  uint16_t baseRegister = 0U;
  uint32_t len = App_FDCAN_DlcToBytes(msg->dlc);

  if (len < 8U)
  {
    return;
  }

  if (msg->id == APP_CAN_ID_STATUS)
  {
    baseRegister = APP_MODBUS_REG_STATUS_BASE;
  }
  else if (msg->id == APP_CAN_ID_MEASURE)
  {
    baseRegister = APP_MODBUS_REG_MEASURE_BASE;
  }
  else
  {
    return;
  }

  for (uint32_t i = 0U; i < 4U; i++)
  {
    uint16_t value = (uint16_t)(((uint16_t)msg->data[i * 2U] << 8U) |
                                (uint16_t)msg->data[(i * 2U) + 1U]);
    App_Modbus_SetHoldingRegister((uint16_t)(baseRegister + i), value);
  }
}

void App_Modbus_OnHoldingRegisterWritten(uint16_t index, uint16_t value)
{
  uint32_t canId = 0U;
  uint8_t data[8] = {0};

  if (index == APP_MODBUS_REG_CMD)
  {
    canId = APP_CAN_ID_MODBUS_CMD;
  }
  else if (index == APP_MODBUS_REG_PARAM)
  {
    canId = APP_CAN_ID_MODBUS_PARAM;
  }
  else
  {
    return;
  }

  data[0] = (uint8_t)((value >> 8U) & 0x00FFU);
  data[1] = (uint8_t)(value & 0x00FFU);

  App_Gateway_QueueCanTx(canId, FDCAN_DLC_BYTES_8, data);
}

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs)
{
  FDCAN_RxHeaderTypeDef rxHeader = {0};
  FdcanRxMessage_t msg = {0};

  if ((hfdcan->Instance != FDCAN1) ||
      ((RxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE) == 0U))
  {
    return;
  }

  if (HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &rxHeader, msg.data) != HAL_OK)
  {
    return;
  }

  msg.id = rxHeader.Identifier;
  msg.dlc = rxHeader.DataLength;

  if (fdcanRxQueueHandle != NULL)
  {
    (void)osMessageQueuePut(fdcanRxQueueHandle, &msg, 0U, 0U);
  }
}

/* USER CODE END 4 */

/* USER CODE BEGIN Header_HeartBeatTask */
/**
  * @brief  Function implementing the heartbeatTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_HeartBeatTask */
void HeartBeatTask(void *argument)
{
  /* USER CODE BEGIN 5 */
  (void)argument;

  for(;;)
  {
    BSP_LED_Toggle(LED_GREEN);
    osDelay(500);
  }
  /* USER CODE END 5 */
}

/* USER CODE BEGIN Header_CanTxTask */
/**
* @brief Function implementing the canTxTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_CanTxTask */
void CanTxTask(void *argument)
{
  /* USER CODE BEGIN CanTxTask */
#if APP_CAN_PERIODIC_TX_ENABLED
  uint8_t txData[64] = {0};
#endif
  CanTxCommand_t cmd;

  (void)argument;

  for(;;)
  {
#if APP_CAN_PERIODIC_TX_ENABLED
    if (osMessageQueueGet(canTxQueueHandle, &cmd, NULL, 1000U) == osOK)
    {
      (void)App_FDCAN_Send(cmd.id, cmd.dlc, cmd.data);
      continue;
    }

    txCounter++;
    for (uint32_t i = 0; i < sizeof(txData); i++)
    {
      txData[i] = (uint8_t)(txCounter + i);
    }

    (void)App_FDCAN_Send(0x123, FDCAN_DLC_BYTES_64, txData);
#else
    if (osMessageQueueGet(canTxQueueHandle, &cmd, NULL, osWaitForever) == osOK)
    {
      (void)App_FDCAN_Send(cmd.id, cmd.dlc, cmd.data);
    }
#endif
  }
  /* USER CODE END CanTxTask */
}

/* USER CODE BEGIN Header_CanRxTask */
/**
* @brief Function implementing the canRxTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_CanRxTask */
void CanRxTask(void *argument)
{
  /* USER CODE BEGIN CanRxTask */
  FdcanRxMessage_t msg;

  (void)argument;

  for(;;)
  {
    if (osMessageQueueGet(fdcanRxQueueHandle, &msg, NULL, osWaitForever) == osOK)
    {
      App_Gateway_UpdateRegistersFromCan(&msg);

      if (msg.id == APP_CAN_ID_STATUS)
      {
        App_Gateway_QueueCanTx(APP_CAN_ID_PHASE1_ECHO, msg.dlc, msg.data);
      }
    }
  }
  /* USER CODE END CanRxTask */
}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM6 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM6)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
