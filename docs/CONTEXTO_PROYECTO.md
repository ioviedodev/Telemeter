# Telemeter · Contexto para retomar el proyecto

**Actualizado el 13 de diciembre de 2026.** Ambas placas ejecutan telemetría. UART verificada y recepción LoRa parcial. Pendientes la estabilidad del enlace y la calibración.

## Objetivo

Medir la humedad del suelo en un nodo remoto y enviar las lecturas por LoRa a una estación base. El enlace debe funcionar sin internet. Se prevé visualizar lecturas, RSSI, SNR y pérdidas de paquetes en una página web local de la base. El ahorro de energía y el riego automático quedan para fases posteriores.

## Entorno y límites

- Carpeta de trabajo original: `C:\Firmware\Firmware\varios\Telemeter`.
- El entorno autorizado es personal y corresponde a `engineering\personaldev`. Respetar las instrucciones de seguridad de AGENTS.md. No acceder al perfil de Ivan ni a recursos corporativos, copiar credenciales o solicitar privilegios de administrador. Este documento no autoriza trabajar desde otra cuenta.
- El usuario ya desarrolla para ESP32 en otro perfil. En el perfil personal no se localizó ESP-IDF en las rutas consultadas. Antes de instalar nada, comprobar si existe una instalación personal o compartida autorizada.
- Se eligió **ESP-IDF nativo en C**. Existe un archivo opcional [platformio.ini](../platformio.ini) creado durante la exploración. Se canceló el intento de preparar ese entorno. No se confirmó su instalación. El diagnóstico no requiere AWS.

## Equipos y cableado

Abrir la [guía interactiva de conexiones](../conexiones.html) en un navegador. Las coordenadas se estimaron a partir de las fotos con el USB hacia abajo. Las fotos originales no están en el proyecto. Confirmar las etiquetas físicas y la continuidad antes de cambiar el cableado con el USB desconectado.

| Característica | Remoto | Base |
|---|---|---|
| Placa | ESP32 DevKit C de 38 pines, marca azul | ESP32 DevKit C de 38 pines, sin marca |
| Identificación | Protoboard blanca, USB blanco | Protoboard amarilla, USB negro |
| Numeración de arriba abajo | 12 a 30 | 19 a 1 |
| Radio indicada por el usuario | REYAX RYLR998 | REYAX RYLR998 |
| Dirección LoRa verificada | 2 | 1 |

Con el chip Nuvoton de frente y la antena arriba, los pines de la radio se leen de izquierda a derecha. Los colores son referencias visuales. En el remoto, los puentes rojo y negro alimentan los rieles izquierdos desde A12 y A25.

| Pin de radio | Destino ESP32 | Remoto | Base |
|---|---|---|---|
| GND | GND | Gris al riel − de A25 | Lila a J6 |
| TXD | GPIO16, RX2 | Blanco a J23 | Azul a A8 |
| RXD | GPIO17, TX2 | Negro a J22 | Verde a A9 |
| RST | Libre | Sin cable | Sin cable |
| VDD | 3V3 | Ocre al riel + de A12 | Amarillo a J19 |

La sonda resistiva YL-69/FC-28 se conecta al módulo HW-103 mediante los cables azul y verde. Solo el remoto lleva sensor.

| Pin HW-103 | Cable | Destino |
|---|---|---|
| VCC | Verde | Riel + de 3,3 V |
| GND | Naranja | Riel − |
| DO | Sin cable | Libre |
| AO | Amarillo | A16, GPIO34, ADC1_CH6 |

El usuario indicó «3 V» sin desglosar las mediciones. La radio admite 2,3 a 3,6 V y su valor típico es 3,3 V. Queda por comprobar la tensión durante la transmisión. Si hay fallos, revisar también la continuidad de cada riel entre sus extremos con el equipo apagado.

## Firmware y pruebas de banco

**Actualización BLE instalada y verificada en COM14.** La [versión BLE](BLE.md) arranca automáticamente. Windows detectó Telemeter-Remoto (BLE 78:21:84:9D:9B:6A). STATUS, READ, STOP y START respondieron correctamente. Quedó activo el envío cada 5 segundos.

ESP-IDF v5.5.1, Python 3.11 y GCC 14.2.0. En una terminal ESP-IDF activada para ESP32, ejecutar `idf.py build`. La aplicación predeterminada es [telemetry.c](../main/telemetry.c). El puente original [main.c](../main/main.c) se selecciona con CONFIG_TELEMETER_DIAGNOSTIC en menuconfig. Ambos equipos respondieron +OK al primer AT del diagnóstico. No usar COM7 ni COM10. Comprobar la MAC antes de grabar porque los puertos pueden cambiar.

Las dos radios RYLR998_REYAX_V1.1.0 ya tenían red 15, base 1 y remoto 2. Partían de 915 MHz, 9,7,1,12 y 22 dBm. Para la prueba se configuraron 923 MHz, 7,9,1,12 y 0 dBm tomando Ecuador como referencia provisional. Confirmar la ubicación antes de repetir las pruebas. La configuración se comprueba al arrancar y tras +READY.

Consola a 115200, 8N1 y fin de línea LF. STATUS muestra el rol. El remoto mide GPIO34 cada 5 s, promedia 32 muestras y arranca sin transmitir. START activa el envío hasta STOP o reinicio. TEST responde a PING sin enviar lecturas periódicas. En la base, PING seguido de un número inicia un intercambio. [bench.py](../tools/bench.py) requiere pyserial y los puertos de la tabla. Ejecutar `python tools/bench.py` para solicitar 100 respuestas y después tres tramas. Se interrumpe al primer fallo.

Cada trama T1 contiene nodo, identificador de arranque, secuencia, segundos, ADC, porcentaje y estado. La base agrega RSSI, SNR y huecos de secuencia desde la primera recepción. PCT=-1 significa sin calibrar. SAT indica un extremo de escala. Obtener lecturas estables en suelo seco y húmedo del mismo tipo, sin saturación, y enviar al remoto `CAL <ADC_seco> <ADC_húmedo>` con los dos números separados por espacios. La calibración es relativa y se pierde al reiniciar.

## Resultado del 13 de diciembre de 2026

**Revisión posterior con powerbank (arranque 5a074c5c).** La base recibió las secuencias 9, 18, 27 y 36 mientras consultaba CRFOP. El firmware anterior las descartaba. Se corrigió el procesamiento de +RCV durante comandos AT y se acortó la reconfiguración. Restablecer MODE o BAND por sí solo no recuperó el flujo. Al reaplicar PARAMETER se observaron las secuencias 78 a 93 sin huecos. Falta determinar la causa del bloqueo original.

La versión instalada en COM13 verifica la configuración y reaplica la modulación tras 12 s sin recepción. Tras 35 s intenta reiniciar la radio y espacia los siguientes intentos. Estos tiempos presuponen el intervalo habitual de 5 s. Con intervalos largos o STOP puede activarse la recuperación sin avería. El monitor tools/base.py alimenta la consola tools/web.py a través de tools/base.log. El remoto conserva su firmware BLE.

**Última prueba tras intercambiar las radios.** STATUS confirmó base COM13 y remoto COM15. Al reiniciar, la base reportó 915 MHz y el remoto 923 MHz. El firmware ajustó la base a 923 MHz. Se recibieron las secuencias 6, 7 y 8 cada 5 segundos. En una prueba de 100 PING respondieron 98 (faltaron 23 y 35 dentro de 850 ms). Se reanudó el envío. No se ha aislado la causa de la pérdida de configuración. El registro siguiente describe la prueba anterior al intercambio.

El usuario autorizó esta sesión en engineering\ivan para Telemeter. Se verificó la MAC en la conexión de grabación. En ambas placas la imagen utiliza 2 MB de los 4 MB detectados.

La base recibió, entre otras, la trama de secuencia 2 del arranque d3533ede con ADC 4095, PCT -1, SAT, RSSI -47 y SNR 13. Hubo también una serie de seis envíos sin recepción. Al enviar PING la radio base reinició y perdió banda, modulación y potencia. No se obtuvo PONG. La última versión instalada en la base restauró los ajustes y mostró RADIO RESTORED. Revisar alimentación en VDD/GND durante TX, contactos y RST. No se ha determinado la causa.

Tras reconectar, COM14 volvió a responder. Se comprobó la MAC y se grabó la actualización con verificación de hash. La base volvió a indicar RADIO RESET en el primer PING. En una prueba independiente (arranque 17ee9a91), el remoto obtuvo +OK en seis envíos a intervalos de 5 s. La base registró solo el primero, con RSSI −50 dBm y SNR 14 dB. LOST=0 en esa trama no contabiliza pérdidas posteriores. El ADC varió entre 2532 y 2735. Falta calibrar con muestras reales. Se envió STOP al terminar.

| Equipo | MAC del ESP32 | Puerto observado | Compilación grabada | Respuesta AT |
|---|---|---|---|---|
| Remoto | `78:21:84:9d:9b:68` | COM15 (1-10.1.1) | BLE y arranque automático | +OK |
| Base | `78:21:84:9d:a8:88` | COM13 (1-10.1.3) | Telemetría con recuperación | +OK |

## Referencias

- [Espressif · Distribución de pines del ESP32-DevKitC](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html)
- [REYAX · Ficha técnica del RYLR998](https://reyax.com/upload/products_download/download_file/RYLR998_EN.pdf)
