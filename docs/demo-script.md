# Demo Script

1. Open Cangaroo and connect SH-C31A / CANable on COM4.
2. Configure CAN-FD with nominal 500Kbps and data 2Mbps.
3. Send CAN-FD standard ID `0x100` with payload:

```text
11 22 33 44 55 66 77 88
```

4. Confirm STM32 echo frame `0x200`.
5. Run EMS simulator:

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --once
```

6. Confirm JSON output contains raw registers:

```text
0x1122 0x3344 0x5566 0x7788
```

7. Send a downlink command:

```powershell
.\.venv-win\Scripts\python.exe pc-tools\ems_simulator.py --port COM3 --write-command 0x0014
```

8. Confirm Cangaroo sees CAN-FD ID `0x300` with payload:

```text
00 14 00 00 00 00 00 00
```
