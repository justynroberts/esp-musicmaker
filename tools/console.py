# MIT License - Copyright (c) fintonlabs.com
"""Drive the device's debug console: console.py PORT step [step ...]
Steps: "t 1 50 180" (fingers), "t" (lift), "stats", "shot:file.png", "wait:0.5", "reset", "reset:1" (seconds to wait)."""
import struct, sys, time, zlib
import serial

W, H = 320, 240

def png(path, raw):
    rows = bytearray()
    for y in range(H):
        rows.append(0)
        for x in range(W):
            v = raw[(y * W + x) * 2] << 8 | raw[(y * W + x) * 2 + 1]
            rows += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))

def main():
    s = serial.Serial(sys.argv[1], 115200, timeout=0.2)
    def drain(sec):
        end = time.time() + sec
        while time.time() < end:
            line = s.readline()
            if line: print("<", line.decode(errors="replace").rstrip())
    for step in sys.argv[2:]:
        if step.startswith("wait:"): drain(float(step[5:])); continue
        if step.startswith("reset"):  # the port vanishes while the board restarts, so reopen it
            s.write(b"reboot\n"); s.close(); end = time.time() + 10
            while True:
                time.sleep(0.5)
                try: s = serial.Serial(sys.argv[1], 115200, timeout=0.2); break
                except serial.SerialException:
                    if time.time() > end: sys.exit("board did not come back")
            drain(float(step[6:] or 2.5)); continue
        if step.startswith("shot:"):
            s.write(b"shot\n")
            want, raw, end = W * H * 2, b"", time.time() + 10
            head = b"SHOT %d\n" % want  # may arrive in pieces, and after other output
            while (at := raw.find(head)) < 0 or len(raw) < at + len(head) + want:
                if time.time() > end: sys.exit(f"no screenshot: got {len(raw)} bytes")
                raw += s.read(max(s.in_waiting, 1))
            print("screenshot", step[5:])
            png(step[5:], raw[at + len(head):at + len(head) + want])
            continue
        print(">", step); s.write(step.encode() + b"\n"); drain(0.15)

main()
