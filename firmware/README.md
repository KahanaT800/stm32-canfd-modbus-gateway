# Firmware

`firmware/stm32_canfd_modbus_gateway` 是本项目的 STM32CubeIDE / CubeMX 固件工程。

## 目标

- Board: NUCLEO-G474RE
- MCU: STM32G474RET
- RTOS: FreeRTOS，使用 CubeMX 生成的 CMSIS-RTOS2 API
- CAN peripheral: FDCAN1
- Modbus physical port: ST-LINK VCP UART

## 已实现逻辑

项目相关的主要文件：

```text
Core/Inc/app_modbus.h
Core/Src/app_modbus.c
Core/Src/main.c
Core/Src/stm32g4xx_it.c
```

主流程：

- 接收 CAN-FD ID `0x100` / `0x101`
- 将 payload word 写入 Modbus holding registers
- 响应 FC03 read holding registers
- 响应 FC06 write single register
- 将 `40020` / `40021` 写入转换为 CAN-FD ID `0x300` / `0x301`

## 构建

1. 使用 STM32CubeIDE 打开 `stm32_canfd_modbus_gateway` 文件夹。
2. Build `Debug` 配置。
3. 通过 ST-LINK 烧录。

`Debug/`、`*.elf`、`*.hex`、`*.map` 等构建产物已在 Git 中忽略。
