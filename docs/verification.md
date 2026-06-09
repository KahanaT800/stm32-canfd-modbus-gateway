# Verification Notes

## Sprint 1 Hardware MVP

Validated on 2026-06-09:

- Cangaroo can transmit CAN-FD ID `0x100`.
- STM32 receives ID `0x100` and echoes ID `0x200`.
- QModMaster can read and write Modbus RTU holding registers through COM3.
- CAN-FD ID `0x100` updates Modbus registers `40001-40004`.
- Modbus write to `40020` triggers STM32 CAN-FD ID `0x300`.

Evidence:

```text
docs/screenshots/can-fd-physical-echo.png
docs/screenshots/can-to-modbus-upstream.png
docs/screenshots/modbus-to-can-downstream.png
docs/screenshots/cangaroo-trace-0x300.png
```

## Sprint 2 PC EMS Simulator

Validated on 2026-06-09:

- `ems_simulator.py --once` reads `40001-40008`.
- JSON Lines and CSV files are generated.
- `--write-command 0x0001` writes Modbus address 19 / display address `40020`.
- Cangaroo sees CAN-FD ID `0x300`.
- 10 Python unit tests pass.

Sample output:

```text
pc-tools/live_output.jsonl
pc-tools/live_output.csv
```
