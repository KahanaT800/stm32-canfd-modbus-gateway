# STM32 CAN-FD Modbus Gateway

STM32G474 + FreeRTOS demo project for a CAN-FD to Modbus RTU industrial gateway, with a PC-side EMS simulator.

The project validates an end-to-end protocol conversion chain:

```text
CAN-FD node / Cangaroo
    -> STM32G474 FDCAN gateway
    -> Modbus RTU holding registers
    -> PC EMS simulator
    -> JSON Lines / CSV snapshots

PC EMS simulator
    -> Modbus RTU FC06 command register
    -> STM32G474 gateway
    -> CAN-FD ID 0x300 / 0x301
    -> Cangaroo trace
```

## Features

- STM32G474 FDCAN normal mode
- CAN-FD standard frame, BRS enabled
- Nominal bitrate 500Kbps, data bitrate 2Mbps
- FreeRTOS tasks and queues for CAN RX, CAN TX, and Modbus processing
- Modbus RTU slave over ST-LINK VCP UART
- Modbus function codes:
  - FC03 Read Holding Registers
  - FC06 Write Single Register
- Fixed CAN ID to holding register mapping
- PC EMS simulator:
  - Modbus RTU polling
  - JSON Lines output
  - CSV output
  - command write to trigger CAN-FD downlink
- 10 Python unit tests for CRC, Modbus frames, transport, and register decoding

## Hardware

| Item | Role |
|------|------|
| NUCLEO-G474RE | STM32G474 gateway board |
| MCP2562FD | CAN-FD transceiver |
| SH-C31A / CANable-compatible adapter | PC CAN-FD interface |
| Breadboard and jumper wires | Physical wiring |
| 120 ohm resistors | CAN bus termination |

Physical wiring evidence:

![Physical wiring](docs/wiring/physical-wiring.png)

## Validated Links

| Link | Result |
|------|--------|
| Cangaroo TX `0x100` -> STM32 RX | Passed |
| STM32 echo `0x200` -> Cangaroo RX | Passed |
| STM32 Modbus RTU FC03 / FC06 | Passed |
| CAN-FD `0x100` -> Modbus `40001-40004` | Passed |
| PC EMS simulator reads `40001-40008` | Passed |
| PC EMS simulator writes `40020` | Passed |
| STM32 sends CAN-FD `0x300` | Passed |

CAN-FD trace evidence:

![Cangaroo trace](docs/screenshots/cangaroo-trace-0x300.png)

## Register Map

Display addresses are shown as 40001-style Modbus holding register addresses. The firmware uses 0-based protocol addresses.

| Display address | Protocol address | Source | Meaning |
|-----------------|------------------|--------|---------|
| 40001 | 0 | CAN ID `0x100` | pack voltage high word |
| 40002 | 1 | CAN ID `0x100` | pack voltage low word |
| 40003 | 2 | CAN ID `0x100` | pack current high word |
| 40004 | 3 | CAN ID `0x100` | pack current low word |
| 40005 | 4 | CAN ID `0x101` | SOC permille |
| 40006 | 5 | CAN ID `0x101` | SOH permille |
| 40007 | 6 | CAN ID `0x101` | status word |
| 40008 | 7 | CAN ID `0x101` | fault code |
| 40020 | 19 | PC command | trigger CAN-FD ID `0x300` |
| 40021 | 20 | PC parameter | trigger CAN-FD ID `0x301` |

## Repository Layout

```text
.
├── firmware/
│   └── stm32_canfd_modbus_gateway/ # STM32CubeIDE / CubeMX project
├── pc-tools/
│   ├── ems_simulator.py          # PC-side Modbus RTU master
│   ├── ems_dashboard.html        # dashboard for screenshots
│   ├── ems_dashboard_zh.html     # Chinese dashboard for screenshots
│   ├── live_output.jsonl         # validated sample output
│   ├── live_output.csv           # validated sample output
│   └── requirements.txt
├── tests/
│   └── test_ems_simulator.py
└── docs/
    ├── screenshots/
    └── wiring/
```

## Firmware Build

1. Open `firmware/stm32_canfd_modbus_gateway` with STM32CubeIDE.
2. Confirm the target board is `NUCLEO-G474RE`.
3. Build the `Debug` configuration.
4. Flash through the onboard ST-LINK.

Key CubeMX / firmware settings:

- FDCAN1 normal mode
- FDCAN TX/RX routed to the MCP2562FD transceiver
- ST-LINK VCP UART used for Modbus RTU
- FreeRTOS CMSIS-RTOS2 API

## PC EMS Simulator

Install dependencies:

```powershell
py -3.12 -m venv .venv-win
.\.venv-win\Scripts\python.exe -m pip install -r pc-tools\requirements.txt
```

Read one snapshot:

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --baud 115200 --slave 1 --once
```

Poll and save JSON Lines / CSV:

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --period-ms 500 --jsonl logs\ems.jsonl --csv logs\ems.csv
```

Write command register `40020` and trigger CAN-FD ID `0x300`:

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --write-command 0x0001
```

Open screenshot dashboards:

```text
pc-tools/ems_dashboard.html
pc-tools/ems_dashboard_zh.html
```

## Tests

Run PC-side tests:

```powershell
.\.venv-win\Scripts\python.exe -m unittest discover -s tests -v
```

Validated result:

```text
Ran 10 tests
OK
```

## Known Limits

- Fixed mapping table only, no dynamic mapping configuration.
- Modbus RTU slave supports FC03 and FC06 for the MVP scope.
- RS-485 physical layer is not used; Modbus RTU runs over ST-LINK VCP UART.
- No ISO 26262 / AUTOSAR production workflow is claimed.
- The EMS values shown in screenshots are decoded from synthetic CAN test payloads, not from a real battery pack.

## Notes

STM32 HAL / CMSIS / FreeRTOS generated files keep their original upstream license notices. Project-specific gateway logic, PC tools, tests, and documentation are included for demonstration and learning purposes.
