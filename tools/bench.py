"""Prueba de banco. Abrir con las dos placas identificadas y la banda verificada."""
import time
import serial

def send(port, cmd):
    port.write((cmd+'\n').encode())

def wait_for(port, marker, timeout):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        line=port.readline().decode(errors='replace').strip()
        if marker in line:
            return line
        if 'CONFIG ERROR' in line or '+ERR=' in line or 'RADIO RESET' in line:
            raise RuntimeError(line)
    raise TimeoutError(marker)

with serial.Serial('COM13',115200,timeout=.1) as base, serial.Serial('COM15',115200,timeout=.1) as remote:
    time.sleep(3)
    for port, role in [(base,'BASE'),(remote,'REMOTE')]:
        send(port,'STATUS')
        print(wait_for(port,'READY '+role,12),flush=True)
    send(remote,'TEST')
    try:
        print(wait_for(remote,'STARTED',3))
        times=[]
        for i in range(1,101):
            start=time.monotonic()
            send(base,f'PING {i}')
            response=wait_for(base,f'RX PONG;{i} ',1.5)
            times.append(round((time.monotonic()-start)*1000))
            if i%10==0:
                print(i,response,flush=True)
            time.sleep(.1)
        print('100/100 RTT ms',min(times),sum(times)/100,max(times),flush=True)
        send(remote,'START')
        for i in range(3):
            print(wait_for(base,'NODE=2 ',7),flush=True)
    finally:
        send(remote,'STOP')
