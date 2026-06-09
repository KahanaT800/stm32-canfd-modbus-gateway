#!/usr/bin/env python3
"""PC-side EMS simulator for the STM32 CAN-FD <-> Modbus RTU gateway."""

from __future__ import annotations

import argparse
import csv
import json
import sys
import time
from dataclasses import asdict, dataclass
from datetime import datetime
from pathlib import Path
from typing import BinaryIO, Iterable, Sequence


READ_START_REGISTER = 0
READ_REGISTER_COUNT = 8
CONTROL_COMMAND_REGISTER = 19
PARAMETER_SET_REGISTER = 20


class ModbusError(Exception):
    """Raised when a Modbus RTU frame is malformed or reports an exception."""


@dataclass(frozen=True)
class EmsSnapshot:
    ts: str
    pack_voltage_v: float
    pack_current_a: float
    soc_pct: float
    soh_pct: float
    status_word: str
    fault_code: str
    quality: str
    raw_registers: list[str]


def crc16_modbus(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            if crc & 0x0001:
                crc = (crc >> 1) ^ 0xA001
            else:
                crc >>= 1
            crc &= 0xFFFF
    return crc


def append_crc(frame_without_crc: bytes) -> bytes:
    crc = crc16_modbus(frame_without_crc)
    return frame_without_crc + crc.to_bytes(2, byteorder="little")


def validate_crc(frame: bytes) -> None:
    if len(frame) < 4:
        raise ModbusError("Modbus RTU frame is too short")
    expected = int.from_bytes(frame[-2:], byteorder="little")
    actual = crc16_modbus(frame[:-2])
    if actual != expected:
        raise ModbusError(f"CRC mismatch: expected 0x{expected:04X}, got 0x{actual:04X}")


def build_read_holding_request(slave: int, start_register: int, count: int) -> bytes:
    validate_u8(slave, "slave")
    validate_u16(start_register, "start_register")
    validate_u16(count, "count")
    if count == 0 or count > 125:
        raise ValueError("count must be in 1..125")
    body = bytes(
        [
            slave,
            0x03,
            (start_register >> 8) & 0xFF,
            start_register & 0xFF,
            (count >> 8) & 0xFF,
            count & 0xFF,
        ]
    )
    return append_crc(body)


def build_write_single_request(slave: int, register: int, value: int) -> bytes:
    validate_u8(slave, "slave")
    validate_u16(register, "register")
    validate_u16(value, "value")
    body = bytes(
        [
            slave,
            0x06,
            (register >> 8) & 0xFF,
            register & 0xFF,
            (value >> 8) & 0xFF,
            value & 0xFF,
        ]
    )
    return append_crc(body)


def parse_read_holding_response(frame: bytes, slave: int, count: int) -> list[int]:
    validate_crc(frame)
    if frame[0] != slave:
        raise ModbusError(f"Unexpected slave id: {frame[0]}")
    function = frame[1]
    if function == 0x83:
        raise ModbusError(f"Modbus exception response: 0x{frame[2]:02X}")
    if function != 0x03:
        raise ModbusError(f"Unexpected function code: 0x{function:02X}")

    byte_count = frame[2]
    expected_byte_count = count * 2
    if byte_count != expected_byte_count:
        raise ModbusError(f"Unexpected byte count: {byte_count}")
    if len(frame) != 3 + byte_count + 2:
        raise ModbusError(f"Unexpected response length: {len(frame)}")

    registers: list[int] = []
    data = frame[3 : 3 + byte_count]
    for index in range(0, len(data), 2):
        registers.append((data[index] << 8) | data[index + 1])
    return registers


def parse_write_single_response(frame: bytes, slave: int, register: int, value: int) -> None:
    validate_crc(frame)
    if frame[0] != slave:
        raise ModbusError(f"Unexpected slave id: {frame[0]}")
    function = frame[1]
    if function == 0x86:
        raise ModbusError(f"Modbus exception response: 0x{frame[2]:02X}")
    if function != 0x06:
        raise ModbusError(f"Unexpected function code: 0x{function:02X}")
    echoed_register = (frame[2] << 8) | frame[3]
    echoed_value = (frame[4] << 8) | frame[5]
    if echoed_register != register or echoed_value != value:
        raise ModbusError(
            "Write echo mismatch: "
            f"register 0x{echoed_register:04X}, value 0x{echoed_value:04X}"
        )


def read_exact(transport: BinaryIO, size: int) -> bytes:
    buffer = bytearray()
    while len(buffer) < size:
        chunk = transport.read(size - len(buffer))
        if not chunk:
            break
        buffer.extend(chunk)
    if len(buffer) != size:
        raise TimeoutError(f"Timed out while reading {size} bytes, got {len(buffer)}")
    return bytes(buffer)


def exchange(transport: BinaryIO, request: bytes, response_size: int) -> bytes:
    reset_input = getattr(transport, "reset_input_buffer", None)
    if callable(reset_input):
        reset_input()
    transport.write(request)
    flush = getattr(transport, "flush", None)
    if callable(flush):
        flush()
    return read_exact(transport, response_size)


def read_holding_registers(
    transport: BinaryIO,
    slave: int,
    start_register: int,
    count: int,
    retries: int = 2,
) -> list[int]:
    request = build_read_holding_request(slave, start_register, count)
    last_error: Exception | None = None
    for _ in range(retries + 1):
        try:
            reset_input = getattr(transport, "reset_input_buffer", None)
            if callable(reset_input):
                reset_input()
            transport.write(request)
            flush = getattr(transport, "flush", None)
            if callable(flush):
                flush()

            header = read_exact(transport, 3)
            function = header[1]
            if function & 0x80:
                frame = header + read_exact(transport, 2)
            else:
                frame = header + read_exact(transport, header[2] + 2)
            return parse_read_holding_response(frame, slave, count)
        except (TimeoutError, ModbusError) as exc:
            last_error = exc
    raise ModbusError(f"Read holding registers failed after retries: {last_error}")


def write_single_register(
    transport: BinaryIO,
    slave: int,
    register: int,
    value: int,
    retries: int = 2,
) -> None:
    request = build_write_single_request(slave, register, value)
    last_error: Exception | None = None
    for _ in range(retries + 1):
        try:
            response = exchange(transport, request, 8)
            parse_write_single_response(response, slave, register, value)
            return
        except (TimeoutError, ModbusError) as exc:
            last_error = exc
    raise ModbusError(f"Write single register failed after retries: {last_error}")


def decode_snapshot(registers: Sequence[int], ts: str | None = None) -> EmsSnapshot:
    if len(registers) < READ_REGISTER_COUNT:
        raise ValueError(f"Need at least {READ_REGISTER_COUNT} registers")

    voltage_mv = u32(registers[0], registers[1])
    current_ma = i32(registers[2], registers[3])
    soc_permille = registers[4]
    soh_permille = registers[5]
    status_word = registers[6]
    fault_code = registers[7]

    return EmsSnapshot(
        ts=ts or timestamp_now(),
        pack_voltage_v=round(voltage_mv / 1000.0, 3),
        pack_current_a=round(current_ma / 1000.0, 3),
        soc_pct=round(soc_permille / 10.0, 1),
        soh_pct=round(soh_permille / 10.0, 1),
        status_word=f"0x{status_word:04X}",
        fault_code=f"0x{fault_code:04X}",
        quality="GOOD" if fault_code == 0 else "FAULT",
        raw_registers=[f"0x{reg & 0xFFFF:04X}" for reg in registers[:READ_REGISTER_COUNT]],
    )


def u32(high_word: int, low_word: int) -> int:
    return ((high_word & 0xFFFF) << 16) | (low_word & 0xFFFF)


def i32(high_word: int, low_word: int) -> int:
    value = u32(high_word, low_word)
    if value & 0x80000000:
        value -= 0x100000000
    return value


def timestamp_now() -> str:
    return datetime.now().astimezone().isoformat(timespec="milliseconds")


def snapshot_json(snapshot: EmsSnapshot) -> str:
    return json.dumps(asdict(snapshot), ensure_ascii=False, separators=(",", ":"))


def append_jsonl(path: Path, snapshot: EmsSnapshot) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as handle:
        handle.write(snapshot_json(snapshot))
        handle.write("\n")


def append_csv(path: Path, snapshot: EmsSnapshot) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    exists = path.exists() and path.stat().st_size > 0
    fieldnames = [
        "ts",
        "pack_voltage_v",
        "pack_current_a",
        "soc_pct",
        "soh_pct",
        "status_word",
        "fault_code",
        "quality",
        "raw_registers",
    ]
    row = asdict(snapshot)
    row["raw_registers"] = " ".join(snapshot.raw_registers)
    with path.open("a", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        if not exists:
            writer.writeheader()
        writer.writerow(row)


def open_serial(port: str, baud: int, timeout_ms: int) -> BinaryIO:
    try:
        import serial  # type: ignore[import-not-found]
    except ImportError as exc:
        raise RuntimeError(
            "pyserial is not installed. Run: python -m pip install -r pc-tools/requirements.txt"
        ) from exc
    return serial.Serial(
        port=port,
        baudrate=baud,
        bytesize=8,
        parity="N",
        stopbits=1,
        timeout=timeout_ms / 1000.0,
    )


def validate_u8(value: int, name: str) -> None:
    if value < 0 or value > 0xFF:
        raise ValueError(f"{name} must be in 0..255")


def validate_u16(value: int, name: str) -> None:
    if value < 0 or value > 0xFFFF:
        raise ValueError(f"{name} must be in 0..65535")


def parse_u16(text: str) -> int:
    try:
        value = int(text, 0)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(f"Invalid integer: {text}") from exc
    if value < 0 or value > 0xFFFF:
        raise argparse.ArgumentTypeError("Value must be in 0..0xFFFF")
    return value


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Poll STM32 holding registers and emit EMS-style JSON/CSV snapshots."
    )
    parser.add_argument("--port", required=True, help="Serial port, for example COM3")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate, default 115200")
    parser.add_argument("--slave", type=int, default=1, help="Modbus slave id, default 1")
    parser.add_argument("--period-ms", type=int, default=500, help="Polling period, default 500")
    parser.add_argument("--timeout-ms", type=int, default=200, help="Serial timeout, default 200")
    parser.add_argument("--retries", type=int, default=2, help="Retries per Modbus request")
    parser.add_argument("--count", type=int, default=None, help="Number of polling cycles")
    parser.add_argument("--once", action="store_true", help="Read one snapshot and exit")
    parser.add_argument("--jsonl", type=Path, help="Append snapshots to this JSON Lines file")
    parser.add_argument("--csv", type=Path, help="Append snapshots to this CSV file")
    parser.add_argument("--write-command", type=parse_u16, help="Write 40020 / address 19")
    parser.add_argument("--write-parameter", type=parse_u16, help="Write 40021 / address 20")
    parser.add_argument(
        "--poll-after-write",
        action="store_true",
        help="Continue polling after write-command/write-parameter",
    )
    return parser


def print_write_event(register: int, value: int) -> None:
    display_address = 40001 + register
    event = {
        "ts": timestamp_now(),
        "event": "write_single_register",
        "display_address": display_address,
        "protocol_address": register,
        "value": f"0x{value:04X}",
    }
    print(json.dumps(event, separators=(",", ":")))


def poll_loop(transport: BinaryIO, args: argparse.Namespace) -> None:
    limit = 1 if args.once else args.count
    cycles = 0
    while limit is None or cycles < limit:
        registers = read_holding_registers(
            transport,
            slave=args.slave,
            start_register=READ_START_REGISTER,
            count=READ_REGISTER_COUNT,
            retries=args.retries,
        )
        snapshot = decode_snapshot(registers)
        print(snapshot_json(snapshot), flush=True)
        if args.jsonl:
            append_jsonl(args.jsonl, snapshot)
        if args.csv:
            append_csv(args.csv, snapshot)

        cycles += 1
        if limit is not None and cycles >= limit:
            break
        time.sleep(args.period_ms / 1000.0)


def run(args: argparse.Namespace) -> None:
    if args.period_ms <= 0:
        raise ValueError("--period-ms must be positive")
    if args.timeout_ms <= 0:
        raise ValueError("--timeout-ms must be positive")
    if args.retries < 0:
        raise ValueError("--retries must be >= 0")

    write_requested = args.write_command is not None or args.write_parameter is not None
    should_poll = (not write_requested) or args.poll_after_write or args.once or args.count is not None

    with open_serial(args.port, args.baud, args.timeout_ms) as transport:
        if args.write_command is not None:
            write_single_register(
                transport,
                slave=args.slave,
                register=CONTROL_COMMAND_REGISTER,
                value=args.write_command,
                retries=args.retries,
            )
            print_write_event(CONTROL_COMMAND_REGISTER, args.write_command)

        if args.write_parameter is not None:
            write_single_register(
                transport,
                slave=args.slave,
                register=PARAMETER_SET_REGISTER,
                value=args.write_parameter,
                retries=args.retries,
            )
            print_write_event(PARAMETER_SET_REGISTER, args.write_parameter)

        if should_poll:
            poll_loop(transport, args)


def main(argv: Iterable[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        run(args)
    except KeyboardInterrupt:
        return 130
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
