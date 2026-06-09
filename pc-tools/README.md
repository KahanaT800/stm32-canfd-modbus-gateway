# PC EMS Simulator

这个工具用 PC 模拟储能 EMS / 上位系统，通过 Modbus RTU 轮询 STM32 网关的 holding registers，并输出 JSON Lines / CSV 状态快照。

## 安装依赖

在 `can-fd-gateway/` 目录下执行：

```bash
python -m pip install -r pc-tools/requirements.txt
```

## 读取一次

先关闭 QModMaster，同一个 COM 口不能被两个软件同时占用。

```bash
python pc-tools/ems_simulator.py --port COM3 --baud 115200 --slave 1 --once
```

## 周期轮询并保存

```bash
python pc-tools/ems_simulator.py --port COM3 --period-ms 500 --jsonl logs/ems.jsonl --csv logs/ems.csv
```

输出字段：

| 字段 | 来源 |
|------|------|
| `pack_voltage_v` | 40001-40002，32-bit unsigned mV |
| `pack_current_a` | 40003-40004，32-bit signed mA |
| `soc_pct` | 40005，permille 转 percent |
| `soh_pct` | 40006，permille 转 percent |
| `status_word` | 40007 |
| `fault_code` | 40008 |
| `quality` | `fault_code == 0` 时为 `GOOD` |

## 下行控制

写 `40020`，触发 STM32 发送 CAN-FD ID `0x300`：

```bash
python pc-tools/ems_simulator.py --port COM3 --write-command 0x0001
```

写 `40021`，触发 STM32 发送 CAN-FD ID `0x301`：

```bash
python pc-tools/ems_simulator.py --port COM3 --write-parameter 0x1234
```

写入后继续读取一次：

```bash
python pc-tools/ems_simulator.py --port COM3 --write-command 0x0001 --once
```

## Demo 顺序

1. Cangaroo 发送 CAN-FD ID `0x100` / `0x101`。
2. STM32 将 payload 写入 holding registers。
3. 运行 `ems_simulator.py --once`，终端看到 JSON 快照。
4. 运行 `--write-command 0x0001`。
5. Cangaroo 抓到 STM32 发出的 CAN-FD ID `0x300`。

## 截图页面

打开 `pc-tools/ems_dashboard.html`，可以直接截图展示 EMS simulator、实物接线、寄存器映射和下行 `0x300` 证据。

中文版截图页：

```text
pc-tools/ems_dashboard_zh.html
```
