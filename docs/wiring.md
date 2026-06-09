# Wiring

The demo uses NUCLEO-G474RE, MCP2562FD, and SH-C31A / CANable-compatible USB-CAN-FD adapter.

Physical setup:

![Physical wiring](wiring/physical-wiring.png)

High-level signal path:

```text
STM32 FDCAN TX/RX
    -> MCP2562FD TXD/RXD
    -> MCP2562FD CANH/CANL
    -> SH-C31A CANH/CANL
    -> Cangaroo on PC
```

Power and termination:

- MCP2562FD VDD and VIO are supplied from the NUCLEO board rails used during validation.
- CANH / CANL are terminated with 120 ohm resistors at the bus ends.
- ST-LINK VCP COM port is used for Modbus RTU.
