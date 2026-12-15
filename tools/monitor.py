"""Consola de Telemeter para las dos placas, con pyserial."""
from contextlib import ExitStack
from pathlib import Path
import time
import serial


def monitor():
    with ExitStack() as stack:
        base, remote = [
            stack.enter_context(serial.Serial(port, 115200, timeout=0.05, write_timeout=1))
            for port in ("COM13", "COM15")
        ]
        log = stack.enter_context(open(Path(__file__).with_name("monitor.log"), "w",
                                       encoding="utf-8", buffering=1))

        def show(message):
            row = time.strftime("%H:%M:%S ") + message
            print(row, flush=True)
            print(row, file=log)

        show(f"Telemeter | {remote.port} remoto | {base.port} base | Ctrl+C para detener")
        show("ADC = lectura cruda. PCT=-1 indica que falta calibrar. Compara SEQ en ambas placas.")
        ports = {base: "BASE", remote: "REMOTE"}
        buffers = {port: bytearray() for port in ports}
        confirmed = set()
        deadline = time.monotonic() + 20
        check = time.monotonic() + 2
        started = False
        try:
            while True:
                now = time.monotonic()
                if not started and now > deadline:
                    raise TimeoutError("No se confirmaron ambas placas. Revisa los puertos.")
                if not started and now >= check:
                    for port in ports.keys() - confirmed:
                        port.write(b"STATUS\n")
                    check = now + 3
                for port, role in ports.items():
                    buf = buffers[port]
                    buf.extend(port.read(port.in_waiting or 1))
                    while b"\n" in buf:
                        raw, _, buf[:] = buf.partition(b"\n")
                        line = raw.decode(errors="replace").strip()
                        if line == "READY " + role:
                            confirmed.add(port)
                            show(f"{port.port} {role} listo")
                        elif line.startswith("LOCAL T1;"):
                            _, _, _, seq, up, adc, pct, state = line.split(";")
                            show(f"REMOTO  SEQ={seq} ADC={adc} PCT={pct} {state} tiempo={up}s")
                        elif line.startswith("NODE="):
                            show("BASE    " + line)
                        elif line.startswith(("RADIO ", "CONFIG ERROR", "STARTED", "STOPPED")):
                            show(f"{port.port} {line}")
                if not started and len(confirmed) == 2:
                    remote.write(b"START\n")
                    started = True
        finally:
            if started and remote.is_open:
                remote.write(b"STOP\n")
                remote.flush()


if __name__ == "__main__":
    try:
        monitor()
    except KeyboardInterrupt:
        print("Monitor detenido.")
    except (OSError, ValueError) as exc:
        print("Error:", exc)
