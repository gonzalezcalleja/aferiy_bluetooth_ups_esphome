# AFERIY P180 · Bluetooth, Home Assistant y NUT con ESPHome

Un ESP32 conecta una AFERIY P180 de 1800 W y 230 V a la red local. Home Assistant muestra la telemetría y permite confirmar ajustes. El ESP32 también responde directamente a los clientes de [Network UPS Tools](https://networkupstools.org/) aunque Home Assistant esté apagado.

```mermaid
flowchart LR
    B["AFERIY P180"] <-->|Bluetooth LE| E["ESP32 con ESPHome"]
    E <-->|API nativa cifrada| H["Home Assistant"]
    E <-->|NUT · TCP 3493| U["upsmon · clientes secundarios"]
```

Las flechas representan comunicaciones. Para mantener la monitorización durante un corte, alimenta también el ESP32 y los equipos de red desde el SAI.

## Origen del componente BLE

El [fork integrado en este repositorio](esphome-p180/) parte de [ulope/esphome-p180](https://github.com/ulope/esphome-p180/tree/2950cc7b33b149a21e6e97f937ac03e5bd9950d5), de **Ulrich Petri (ulope) y colaboradores**. El soporte inicial para la P180 procede de [enelson493/esphome-p180](https://github.com/enelson493/esphome-p180). La [importación original](https://github.com/gonzalezcalleja/aferiy_bluetooth_ups_esphome/commit/6f80317099762de52c35573cef15de481ef79df1) permite comparar el código antes y después de la adaptación.

Sobre la lectura BLE original añadimos diagnósticos de conexión, detección de datos obsoletos y controles confirmados para el límite de carga AC, la carga silenciosa y el modo ECO. El [servidor NUT](components/aferiy_nut/) funciona por separado y ofrece telemetría a los clientes `upsmon`. Consulta los [cambios por archivo y las protecciones](esphome-p180/README.md#qué-añade-este-fork).

## Preparación

Usa ESPHome 2026.12.2. El ejemplo utiliza un ESP32 con BLE y Wi-Fi, ESP-IDF y la placa `esp32dev`. Adapta la placa y revisa los pines antes de instalar.

Descarga el [ZIP de la rama principal](https://github.com/gonzalezcalleja/aferiy_bluetooth_ups_esphome/archive/refs/heads/main.zip) y descomprímelo o clona el repositorio.

```sh
git clone https://github.com/gonzalezcalleja/aferiy_bluetooth_ups_esphome.git
cd aferiy_bluetooth_ups_esphome
```

El proyecto incluye los dos componentes locales. Si vienes de la versión con parche, actualiza el YAML y conserva esta estructura. Ya no hace falta ejecutar `prepare.py` ni descargar el componente por separado.

```text
aferiy.yaml
components/
└── aferiy_nut/
esphome-p180/
└── components/
    └── p180/
```

Crea un archivo privado `secrets.yaml` junto a [aferiy.yaml](aferiy.yaml). Sustituye todos los marcadores. Usa la MAC BLE de la estación y la IPv4 de origen del cliente NUT.

```yaml
wifi_ssid: "<red Wi-Fi>"
wifi_password: "<contraseña Wi-Fi>"
battery_mac: "<MAC Bluetooth de la estación>"
api_key: "<clave de la API en Base64>"
ota_password: "<contraseña OTA>"
nut_client_ip: "<IPv4 del cliente NUT>"
nut_client_password: "<contraseña NUT>"
```

Genera la clave de la API con `openssl rand -base64 32`. Para OTA y NUT genera dos contraseñas distintas ejecutando `openssl rand -hex 24` dos veces.

- **ESPHome Builder**. Copia `aferiy.yaml`, `components/aferiy_nut/` y `esphome-p180/components/p180/` al directorio de configuraciones respetando las rutas anteriores. Añade las claves a los secretos existentes. Valida e instala por USB la primera vez.
- **CLI**. Ejecuta `esphome config aferiy.yaml`, después `esphome compile aferiy.yaml` y finalmente `esphome upload aferiy.yaml`.

### Ethernet, temperaturas y LED opcionales

Para una WT32-ETH01 cambia la placa a `wt32-eth01`, descomenta el bloque `packages` y copia [extras-wt32.yaml](extras-wt32.yaml). El paquete prioriza Ethernet sobre Wi-Fi, alterna dos sondas Dallas en GPIO14 y configura una barra WS2812 de diez LED en GPIO33, apagada al arrancar. Define `probe_a_address` y `probe_b_address` en los secretos con las direcciones 1-Wire en hexadecimal. Si solo quieres Ethernet, conserva en el paquete los bloques `network`, `ethernet` y `text_sensor`.

## Home Assistant

Añade el nodo mediante la integración **ESPHome** con la clave de la API. El estado se consulta cada 5 segundos y los ajustes cada minuto. Tras arrancar, espera la primera lectura de los ajustes. Hay sensores de carga, autonomía, potencia, tensión, frecuencia, salidas, firmware y calidad BLE. Los registros experimentales dependen del modelo y del firmware.

| Ajuste | Cómo se aplica | Comprobación |
| --- | --- | --- |
| Límite de carga AC | Propón un entero del 60 al 100 % y pulsa **Confirmar límite de carga AC** | Lectura de H27 en décimas de porcentaje |
| Carga silenciosa | Selecciona **Activar** o **Desactivar** y pulsa **Confirmar carga silenciosa** | R75, bit 6 |
| Modo ECO experimental | Selecciona la propuesta y pulsa **Confirmar modo ECO** | R75, bit 13 |

Confirma un solo cambio en 60 segundos. La selección por sí sola no escribe. El componente relee el estado antes de enviar, verifica el resultado después y no repite la escritura automáticamente. Consulta el sensor de resultado y el valor real. El límite de carga AC es independiente del umbral de batería baja de NUT.

**Precaución con cargas críticas.** Los dos modos comparten R75 con la salida AC. El componente exige red y salida válidas, mantiene activo el bit AC y bloquea el apagado remoto y los cambios de otros bits. Estas comprobaciones protegen el comando. La continuidad de la alimentación depende del inversor y del firmware. El modo ECO puede consumir la reserva de batería con la red presente. Comprueba la compatibilidad con una carga no crítica antes de utilizar estos controles.

## Clientes NUT y upsmon

El ESP32 publica el SAI `aferiy` en TCP 3493. Autoriza la IP del cliente en `aferiy_nut.clients`. Desde ese equipo sustituye `IP_DEL_ESP` por la dirección del nodo y prueba las lecturas.

```sh
upsc aferiy@IP_DEL_ESP:3493
upsc aferiy@IP_DEL_ESP:3493 ups.status
upsc aferiy@IP_DEL_ESP:3493 driver.state
```

Ejemplo para [upsmon.conf](https://networkupstools.org/docs/man/upsmon.conf.html) en un cliente secundario. Sustituye la dirección y el marcador por la contraseña NUT configurada.

```text
MONITOR aferiy@IP_DEL_ESP:3493 1 monitor CONTRASENA_NUT secondary
```

El servidor admite hasta ocho sesiones IPv4. Para añadir clientes repite la entrada con IP propia, usuario único y contraseña de 20 a 64 caracteres alfanuméricos, puntos, guiones o guiones bajos. Duplica los diagnósticos por usuario reemplazando `monitor` en nombres y lambdas.

- **Sesiones autenticadas** cuenta los clientes que han completado el inicio de sesión. Una consulta con `upsc` puede funcionar con cero sesiones.
- **Lectura reciente** indica una lectura correcta en los últimos 150 segundos. También se muestran los segundos desde la última lectura y los inicios de sesión rechazados. Las consultas anónimas se atribuyen por IP.
- **Red de confianza**. Las IP autorizadas pueden consultar sin contraseña. La autenticación de `upsmon` viaja sin TLS. Restringe el puerto 3493 a la red local.

### Cortes y pérdida de Bluetooth

`OL` indica red eléctrica y `OB` funcionamiento en batería. La autonomía se publica en segundos durante la descarga. Antes de recibir datos válidos, el servidor devuelve `DATA-STALE`. Al perder BLE, pasar 20 segundos sin muestras completas o recibir lecturas incoherentes, conserva el último `OL` u `OB`, retira las mediciones y marca `driver.state` como `stale`. Una pérdida prolongada impide detectar el agotamiento real.

**El aviso de batería baja está desactivado por defecto** mediante `enable_low_battery: false`. Si lo habilitas, se anuncia `LB` cuando la carga o la autonomía alcanzan su umbral en batería durante el periodo de confirmación. Ajusta los tres valores en ESPHome o Home Assistant. Los valores guardados prevalecen sobre los iniciales.

El servidor implementa un subconjunto de NUT sin modo primario, apagado forzado ni escritura de ajustes por NUT. Revisa las políticas de cada cliente, especialmente `DEADTIME`, `HOSTSYNC` y `MINSUPPLIES`. Un cliente puede apagar el sistema por pérdida de comunicaciones aunque el ESP32 no anuncie `LB`.
