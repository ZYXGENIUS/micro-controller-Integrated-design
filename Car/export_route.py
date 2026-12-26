"""Decode the Flash or SRAM snapshot taken by ReadCar.cmd."""
import csv
import struct
import sys
from pathlib import Path

EVENTS = "leg_start drive front left right time_turn wall_turn finished sample edge_turn motor_pins".split()
ACTIONS = "stop forward reverse turn_left turn_right veer_left veer_right".split()
FIELDS = "ms leg event motion motion_ms mm PB8_CCR3 PB9_CCR4 servo_us boost motor_gpio result".split()


def decode(data):
    if len(data) != 8212:
        raise ValueError("Wrong snapshot length")
    magic, count, result = struct.unpack_from("<II12s", data)
    if magic != 0x31545243 or not count:
        raise ValueError("No V1 log found. Check firmware and map file.")
    if count > 512:
        print("Older events overwritten:", count - 512)
    records = [data[20 + (i % 512)*16:36 + (i % 512)*16]
               for i in range(max(0, count - 512), count)]
    return format_rows(records, result)


def format_rows(records, result):
    rows = []
    drive = None
    for record in records:
        ms, mm, r, l, servo, leg, event, action, boost = struct.unpack("<IhHHHBBBB", record)
        if event >= len(EVENTS) or action >= len(ACTIONS):
            raise ValueError("Invalid event")
        if event == 1:
            if drive is not None:
                drive[4] = ms - drive[0]
            drive = None
        # The firmware resumes forward drive just before incrementing the leg.
        if event == 1 and action == 1 and rows and rows[-1][3] in ("turn_left", "turn_right"):
            leg += 1
        row = [ms, leg, EVENTS[event], ACTIONS[action], "", mm or "",
               r, l, servo, boost, "", ""]
        if EVENTS[event] == "motor_pins":
            row[5] = ""
            row[-2] = f"0x{mm:02X}"
        if event == 1:
            drive = row
        rows.append(row)
    if rows[-1][2] == "finished":
        rows[-1][-1] = result.split(b"\0")[0].decode("ascii")
    else:
        rows[-1][-1] = "INTERRUPTED"
    return rows


def incremental(slot):
    magic, seq, inverse, marker = struct.unpack_from("<IIIH", slot)
    if magic != 0x32545243 or seq ^ inverse != 0xffffffff or marker != 0x51A7:
        return None
    records = []
    for pos in range(36, len(slot) - 17, 18):
        if struct.unpack_from("<H", slot, pos + 16)[0] != 0x51A7:
            break
        records.append(slot[pos:pos+16])
        if slot[pos+13] == 7:
            break
    if not records:
        return None
    return seq, format_rows(records, slot[16:28])


def runs(data):
    if len(data) == 8212:  # Legacy SRAM export
        return [(0, decode(data))]
    if len(data) not in (0x4800, 0xA000):
        raise ValueError("Wrong Flash region length")
    logs = []
    size = len(data) // 2
    for base in (0, size):
        slot = data[base:base+size]
        try:
            if slot[:4] == b"CRT1":
                seq, marker = struct.unpack_from("<IH", slot, 8212)
                if marker == 0x51A7 and seq:
                    logs.append((seq, decode(slot[:8212])))
            else:
                run = incremental(slot)
                if run:
                    logs.append(run)
        except ValueError as error:
            print("Unreadable slot", hex(base), error)
    if len(data) == 0xA000 and data[0x5000:0x5004] != b"CRT2":
        try:
            logs.extend(runs(data[-0x4800:])[-1 if logs else -2:])
        except ValueError:
            pass
    if not logs:
        raise ValueError("No committed records found")
    return sorted(logs)


if __name__ == "__main__":
    path = Path(sys.argv[1])
    for seq, rows in runs(path.read_bytes()):
        csv_path = path.with_name(path.stem + (f"_run{seq}" if seq else "") + ".csv")
        with csv_path.open("x", encoding="utf-8-sig", newline="") as out:
            csv.writer(out).writerows([FIELDS, *rows])
        print(csv_path, "leg", rows[-1][1], rows[-1][-1])
