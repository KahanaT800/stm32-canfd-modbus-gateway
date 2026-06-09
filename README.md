# STM32 CAN-FD 与 Modbus RTU 工业网关

[English version](README_en.md)

这是一个基于 STM32G474 + FreeRTOS 的工业通信网关 demo。项目把 CAN-FD 总线上的数据映射到 Modbus RTU holding registers，并支持 PC 端 EMS simulator 通过 Modbus 写控制寄存器，再由 STM32 转成 CAN-FD 下行帧。

这个项目验证了一条完整的协议转换链路：

```text
CAN-FD 节点 / Cangaroo
    -> STM32G474 FDCAN 网关
    -> Modbus RTU holding registers
    -> PC EMS simulator
    -> JSON Lines / CSV 采样输出

PC EMS simulator
    -> Modbus RTU FC06 写控制寄存器
    -> STM32G474 网关
    -> CAN-FD ID 0x300 / 0x301
    -> Cangaroo 抓包验证
```

## 功能

- STM32G474 FDCAN normal mode
- CAN-FD standard frame，BRS enabled
- 仲裁段 500Kbps，数据段 2Mbps
- FreeRTOS task / queue 组织 CAN RX、CAN TX、Modbus 处理流程
- 通过 ST-LINK VCP UART 实现 Modbus RTU slave
- 支持 Modbus 功能码：
  - FC03 Read Holding Registers
  - FC06 Write Single Register
- 固定 CAN ID 与 holding register 映射表
- PC EMS simulator 支持：
  - Modbus RTU 轮询
  - JSON Lines 输出
  - CSV 输出
  - 写控制寄存器触发 CAN-FD 下行帧
- 10 个 Python 单元测试覆盖 CRC、Modbus frame、transport mock 和寄存器解码

## 硬件

| 器件 | 作用 |
|------|------|
| NUCLEO-G474RE | STM32G474 网关主控板 |
| MCP2562FD | CAN-FD 收发器 |
| SH-C31A / CANable-compatible adapter | PC 侧 CAN-FD 接口 |
| 面包板和杜邦线 | 物理接线 |
| 120 ohm 电阻 | CAN bus 终端电阻 |

物理接线实物：

![Physical wiring](docs/wiring/physical-wiring.png)

## 已验证链路

| 链路 | 结果 |
|------|------|
| Cangaroo TX `0x100` -> STM32 RX | 通过 |
| STM32 echo `0x200` -> Cangaroo RX | 通过 |
| STM32 Modbus RTU FC03 / FC06 | 通过 |
| CAN-FD `0x100` -> Modbus `40001-40004` | 通过 |
| PC EMS simulator 读取 `40001-40008` | 通过 |
| PC EMS simulator 写入 `40020` | 通过 |
| STM32 发出 CAN-FD `0x300` | 通过 |

CAN-FD 下行抓包：

![Cangaroo trace](docs/screenshots/cangaroo-trace-0x300.png)

## 寄存器映射

表里的显示地址采用常见的 `40001` 风格；固件内部使用 Modbus 协议地址，也就是从 0 开始的偏移地址。

| 显示地址 | 协议地址 | 来源 | 含义 |
|----------|----------|------|------|
| 40001 | 0 | CAN ID `0x100` | pack voltage high word |
| 40002 | 1 | CAN ID `0x100` | pack voltage low word |
| 40003 | 2 | CAN ID `0x100` | pack current high word |
| 40004 | 3 | CAN ID `0x100` | pack current low word |
| 40005 | 4 | CAN ID `0x101` | SOC permille |
| 40006 | 5 | CAN ID `0x101` | SOH permille |
| 40007 | 6 | CAN ID `0x101` | status word |
| 40008 | 7 | CAN ID `0x101` | fault code |
| 40020 | 19 | PC command | 触发 CAN-FD ID `0x300` |
| 40021 | 20 | PC parameter | 触发 CAN-FD ID `0x301` |

## 目录结构

```text
.
├── firmware/
│   └── stm32_canfd_modbus_gateway/ # STM32CubeIDE / CubeMX 工程
├── pc-tools/
│   ├── ems_simulator.py            # PC 端 Modbus RTU master
│   ├── ems_dashboard.html          # 截图用英文 dashboard
│   ├── ems_dashboard_zh.html       # 截图用中文 dashboard
│   ├── live_output.jsonl           # 实机验证输出
│   ├── live_output.csv             # 实机验证输出
│   └── requirements.txt
├── tests/
│   └── test_ems_simulator.py
└── docs/
    ├── screenshots/
    └── wiring/
```

## 固件构建

1. 使用 STM32CubeIDE 打开 `firmware/stm32_canfd_modbus_gateway`。
2. 确认目标板为 `NUCLEO-G474RE`。
3. Build `Debug` 配置。
4. 通过板载 ST-LINK 烧录。

关键 CubeMX / firmware 配置：

- FDCAN1 normal mode
- FDCAN TX/RX 接到 MCP2562FD 收发器
- ST-LINK VCP UART 用作 Modbus RTU 串口
- FreeRTOS CMSIS-RTOS2 API

## PC EMS Simulator

安装依赖：

```powershell
py -3.12 -m venv .venv-win
.\.venv-win\Scripts\python.exe -m pip install -r pc-tools\requirements.txt
```

读取一次 EMS 快照：

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --baud 115200 --slave 1 --once
```

周期轮询并保存 JSON Lines / CSV：

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --period-ms 500 --jsonl logs\ems.jsonl --csv logs\ems.csv
```

写入控制寄存器 `40020`，触发 CAN-FD ID `0x300`：

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --write-command 0x0001
```

截图页面：

```text
pc-tools/ems_dashboard_zh.html
pc-tools/ems_dashboard.html
```

## 测试

运行 PC 端单元测试：

```powershell
.\.venv-win\Scripts\python.exe -m unittest discover -s tests -v
```

已验证结果：

```text
Ran 10 tests
OK
```

## 当前边界

- 当前使用固定映射表，没有实现动态映射配置。
- MVP 范围内 Modbus RTU slave 支持 FC03 和 FC06。
- Modbus RTU 运行在 ST-LINK VCP UART 上，没有使用 RS-485 物理层。
- 不包含 ISO 26262 / AUTOSAR 量产流程。
- 截图中的 EMS 数值来自合成 CAN 测试 payload，不代表真实电池包数据。

## 说明

STM32 HAL / CMSIS / FreeRTOS 生成文件保留原始 license notice。项目特定的网关逻辑、PC 工具、测试和文档用于技术演示与学习。
