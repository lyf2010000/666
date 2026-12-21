"""Bounded dual-axis gearbox speed test. Requires pyserial; run explicitly."""
import argparse
import re
import time
import serial


def main():
    parser = argparse.ArgumentParser(description="DUAL + JV speed test with 100-ms JH heartbeat")
    parser.add_argument("--port", required=True)
    parser.add_argument("--rpm", type=float, required=True, help="Output RPM, -7.5 to +7.5")
    parser.add_argument("--seconds", type=float, default=3.0, help="Duration, 0 to 30 seconds")
    args = parser.parse_args()
    if not (-7.5 <= args.rpm <= 7.5 and 0 < args.seconds <= 30):
        parser.error("RPM or duration outside bench limits")
    port = serial.Serial(port=None, baudrate=115200, timeout=0.02)
    port.dtr = False
    port.rts = False
    port.port = args.port
    buffer = ""

    def send(command):
        port.write((command + "\n").encode("ascii"))
        port.flush()

    def window(seconds, heartbeat=False, active=False):
        nonlocal buffer
        end = time.monotonic() + seconds
        next_heartbeat = time.monotonic()
        saw_active = False
        while time.monotonic() < end:
            if heartbeat and time.monotonic() >= next_heartbeat:
                send("JH")
                next_heartbeat = time.monotonic() + 0.1
            buffer += port.read(4096).decode("ascii", "replace")
            while "\n" in buffer:
                line, buffer = buffer.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                print(line, flush=True)
                saw_active |= "DUAL A=" in line
                if active and "DUAL_END" in line:
                    raise RuntimeError("Controller stopped: " + line)
                match = re.search(r"IQ=([-\d.]+),([-\d.]+)", line)
                if match and max(abs(float(x)) for x in match.groups()) > 0.60:
                    raise RuntimeError("Nominal current telemetry above bench guard")
        return saw_active

    try:
        port.open()
        port.reset_input_buffer()
        send("STOP")
        window(0.3)
        send("DUAL")  # Requires stored electrical calibration; normal DUAL does not align.
        if not window(1.3, active=True):
            raise RuntimeError("No active telemetry")
        send("JV1={0};JV2={0}".format(args.rpm))
        window(args.seconds, heartbeat=True, active=True)
        send("JV1=0;JV2=0")
        window(abs(args.rpm) / 3.0 + 1.0, heartbeat=True, active=True)
    finally:
        if port.is_open:
            try:
                send("STOP")
                window(0.5)
            finally:
                port.close()


if __name__ == "__main__":
    main()
