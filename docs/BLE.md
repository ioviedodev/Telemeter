# Telemeter-Remoto

La versión BLE inicia los envíos LoRa cada 5 segundos cuando la radio está lista. El teléfono solo se necesita para cambiar el estado o consultar el sensor. El control está abierto a dispositivos cercanos, sin PIN ni autenticación.

1. En nRF Connect, busca **Telemeter-Remoto** y conecta desde la aplicación.
2. Abre Nordic UART Service, UUID `6e400001-b5a3-f393-e0a9-e50e24dcca9e`.
3. Activa las notificaciones de TX (`6e400003…`). También puedes leer allí la última respuesta.
4. Escribe en RX (`6e400002…`) un comando por operación en texto UTF-8, en mayúsculas, sin comillas. Espera la respuesta antes del siguiente.

| Comando | Resultado |
|---|---|
| `STATUS` | Estado de envío, intervalo y calibración. Por ejemplo, `ON 5s UNCAL`. |
| `STOP` | Pausa los envíos. Responde `STOPPED`. |
| `START` | Reanuda y envía una muestra inmediata si la radio está lista. |
| `READ` | Toma 32 muestras y devuelve ADC y PCT incluso en pausa. PCT=-1 indica porcentaje no disponible. |
| `INTERVAL 10` | Cambia el intervalo a 10 segundos. Admite enteros de 5 a 3600. |
| `CAL <seco> <húmedo>` | Sustituye los dos argumentos por lecturas ADC distintas del mismo suelo entre 0 y 4095. Evita usar valores saturados. |

Al desconectar el teléfono se conservan los ajustes. Al reiniciar se vuelve a 5 segundos, sin calibración y con arranque automático. Para verificar la recepción LoRa, usa la consola de la base con `python tools/base.py`. Una respuesta BLE solo confirma la operación local.
