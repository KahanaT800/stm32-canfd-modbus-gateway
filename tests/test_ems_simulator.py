import importlib.util
import sys
import unittest
from pathlib import Path


MODULE_PATH = Path(__file__).resolve().parents[1] / "pc-tools" / "ems_simulator.py"
SPEC = importlib.util.spec_from_file_location("ems_simulator", MODULE_PATH)
ems = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
sys.modules[SPEC.name] = ems
SPEC.loader.exec_module(ems)


class FakeSerial:
    def __init__(self, response: bytes):
        self.response = bytearray(response)
        self.writes = []

    def write(self, data: bytes) -> int:
        self.writes.append(data)
        return len(data)

    def read(self, size: int) -> bytes:
        if not self.response:
            return b""
        chunk = self.response[:size]
        del self.response[:size]
        return bytes(chunk)

    def flush(self) -> None:
        pass

    def reset_input_buffer(self) -> None:
        pass


class EmsSimulatorTests(unittest.TestCase):
    def test_crc16_known_read_request(self):
        request = ems.build_read_holding_request(1, 0, 2)
        self.assertEqual(request.hex(" ").upper(), "01 03 00 00 00 02 C4 0B")

    def test_crc16_known_write_request(self):
        request = ems.build_write_single_request(1, 19, 1)
        self.assertEqual(request.hex(" ").upper(), "01 06 00 13 00 01 B9 CF")

    def test_parse_read_holding_response(self):
        body = bytes.fromhex("01 03 04 11 22 33 44")
        response = ems.append_crc(body)
        self.assertEqual(ems.parse_read_holding_response(response, 1, 2), [0x1122, 0x3344])

    def test_parse_read_holding_response_rejects_bad_crc(self):
        response = bytes.fromhex("01 03 04 11 22 33 44 00 00")
        with self.assertRaises(ems.ModbusError):
            ems.parse_read_holding_response(response, 1, 2)

    def test_parse_exception_response(self):
        response = ems.append_crc(bytes.fromhex("01 83 02"))
        with self.assertRaisesRegex(ems.ModbusError, "exception"):
            ems.parse_read_holding_response(response, 1, 1)

    def test_read_holding_registers_uses_transport(self):
        response = ems.append_crc(bytes.fromhex("01 03 04 00 05 DC 78"))
        serial = FakeSerial(response)
        registers = ems.read_holding_registers(serial, slave=1, start_register=0, count=2, retries=0)
        self.assertEqual(registers, [0x0005, 0xDC78])
        self.assertEqual(serial.writes[0], ems.build_read_holding_request(1, 0, 2))

    def test_write_single_register_validates_echo(self):
        response = ems.build_write_single_request(1, 19, 1)
        serial = FakeSerial(response)
        ems.write_single_register(serial, slave=1, register=19, value=1, retries=0)
        self.assertEqual(serial.writes[0], response)

    def test_decode_snapshot(self):
        registers = [0x0005, 0xDC78, 0xFFFF, 0xCFC4, 835, 962, 3, 0]
        snapshot = ems.decode_snapshot(registers, ts="2026-06-09T22:30:00.000+09:00")
        self.assertEqual(snapshot.pack_voltage_v, 384.12)
        self.assertEqual(snapshot.pack_current_a, -12.348)
        self.assertEqual(snapshot.soc_pct, 83.5)
        self.assertEqual(snapshot.soh_pct, 96.2)
        self.assertEqual(snapshot.status_word, "0x0003")
        self.assertEqual(snapshot.fault_code, "0x0000")
        self.assertEqual(snapshot.quality, "GOOD")

    def test_snapshot_json_is_json_line(self):
        snapshot = ems.decode_snapshot([0, 1, 0, 2, 500, 900, 0, 1], ts="ts")
        line = ems.snapshot_json(snapshot)
        self.assertIn('"quality":"FAULT"', line)
        self.assertNotIn("\n", line)

    def test_parse_u16_accepts_hex_and_rejects_out_of_range(self):
        self.assertEqual(ems.parse_u16("0x1234"), 0x1234)
        with self.assertRaises(Exception):
            ems.parse_u16("0x10000")


if __name__ == "__main__":
    unittest.main()
