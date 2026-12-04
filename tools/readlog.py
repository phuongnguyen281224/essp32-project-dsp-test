"""Đọc Serial trong N giây rồi thoát, để agent đọc log mà không bị treo.

Dùng: py -3.11 tools/readlog.py COMx [giây]
"""
import sys
import time

import serial

port = sys.argv[1]
seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 8
deadline = time.monotonic() + seconds
with serial.Serial(port, 115200, timeout=0.2) as ser:
    while time.monotonic() < deadline:
        line = ser.readline()
        if line:
            print(line.decode("utf-8", "replace").rstrip(), flush=True)
