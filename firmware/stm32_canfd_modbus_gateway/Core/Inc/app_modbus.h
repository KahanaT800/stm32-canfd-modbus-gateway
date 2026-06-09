#ifndef APP_MODBUS_H
#define APP_MODBUS_H

#include <stdint.h>

void App_ModbusTask(void *argument);
uint16_t App_Modbus_GetHoldingRegister(uint16_t index);
void App_Modbus_SetHoldingRegister(uint16_t index, uint16_t value);
void App_Modbus_OnHoldingRegisterWritten(uint16_t index, uint16_t value);

#endif /* APP_MODBUS_H */
