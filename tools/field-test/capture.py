#!/usr/bin/env python3
"""Save a SignalScout's USB serial output with the computer's time in front of every line, so the
log lines up with a flight list written from a phone or watch clock.

  python3 capture.py /dev/ttyACM0 capture.txt      (Windows: COM5)

Needs pyserial (python3 -m pip install pyserial). Stop with Ctrl+C.
"""
import sys, time

def main(port, path):
    import serial  # imported here so metrics.py and the tests need nothing installed
    link = serial.Serial(timeout=1, baudrate=115200)
    link.port = port
    link.dtr = link.rts = False   # set before open: on the C5's USB-Serial/JTAG they hold the chip in download mode
    link.open()
    with link, open(path, "a", encoding="utf-8") as out:
        print(f"Saving {port} to {path}. Ctrl+C stops.")
        while True:
            line = link.readline().decode("utf-8", "replace").rstrip()
            if line:
                out.write(f"{time.time():.3f} {line}\n"); out.flush()
                if " ALERT " in line: print(line)

if __name__ == "__main__":
    if len(sys.argv) != 3: sys.exit(__doc__)
    try: main(*sys.argv[1:])
    except KeyboardInterrupt: pass
