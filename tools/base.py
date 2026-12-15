"""Monitor de recepción autónomo. Solo abre COM13."""
from pathlib import Path
import time
import serial


def main():
    with serial.Serial("COM13", 115200, timeout=1) as port, \
            Path(__file__).with_name("base.log").open("a", encoding="utf8", buffering=1) as log:
        def show(text):
            row = time.strftime("%Y-%m-%d %H:%M:%S ") + text
            print(row, flush=True)
            print(row, file=log)

        show("Telemeter | BASE COM13 | Solo recepción | Ctrl+C para salir")
        last = time.monotonic()
        notice = last + 12
        check = last + 2
        alive = None
        port.dtr = False
        port.rts = False
        received = 0
        while True:
            line = port.readline().decode(errors="replace").strip()
            now = time.monotonic()
            if now >= check:
                port.write(b"STATUS\n")
                check = now + 10
            if line in ("READY BASE", "CONFIG ERROR BASE"):
                alive = now
            if line.startswith("NODE="):
                received += 1
                show(f"RX #{received}  {line}")
                last, notice = now, now + 12
            elif line.startswith(("ROLE ", "RADIO ", "CONFIG ERROR", "READY", "UART OK", "AT+", "RX ")):
                show(line)
                if line == "ROLE REMOTE":
                    raise RuntimeError("COM13 corresponde al remoto")
            if now >= notice:
                state = "ESP32 responde" if alive and now-alive < 15 else "Sin respuesta a STATUS"
                show(f"{state} | Sin telemetría LoRa durante {int(now-last)} s | Recibidos: {received}")
                notice = now + 10


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
