# AFERIY P180 · Bluetooth y NUT con ESPHome

Un ESP32 lee la AFERIY P180 por Bluetooth LE mediante [esphome-p180](https://github.com/ulope/esphome-p180) y publica sus mediciones en la red local. El componente `aferiy_nut` ofrece un subconjunto de [Network UPS Tools](https://networkupstools.org/) para consultas y monitores secundarios. Funciona de forma autónoma tras configurar el ESP32.

El ejemplo está pensado para la **P180 de 1800 W y 230 V**. Comprueba que la salida AC esté activa. El cálculo de carga usa 1800 W como potencia nominal y la validación admite una salida de 180 a 265 V y de 45 a 65 Hz.

## Configuración

1. Descarga el repositorio y conserva `aferiy.yaml` junto a la carpeta `components/`. Usa ESPHome 2026.12.2 y adapta `esp32.board` a tu placa con BLE y Wi-Fi.
2. Crea un archivo privado `secrets.yaml` junto al ejemplo. Sustituye todos los marcadores. La MAC es la de la estación Bluetooth y la IPv4 es la del equipo que consultará el SAI.
3. Genera la clave de la API con `openssl rand -base64 32`. Para cada contraseña de OTA y NUT ejecuta por separado `openssl rand -hex 24`.

```yaml
wifi_ssid: "<nombre de la red>"
wifi_password: "<contraseña de la red>"
battery_mac: "<MAC Bluetooth de la estación>"
api_key: "<clave de la API en Base64>"
ota_password: "<contraseña OTA>"
nut_client_ip: "<IPv4 de origen del cliente>"
nut_client_password: "<contraseña NUT>"
```

Valida, compila e instala desde ESPHome Builder o con la CLI. Para la primera instalación conecta la placa por USB.

```sh
esphome config aferiy.yaml
esphome run aferiy.yaml
```

## Consulta y clientes

Desde la IPv4 autorizada, sustituye `IP_DEL_ESP` por la dirección del ESP32.

```sh
upsc aferiy@IP_DEL_ESP:3493
upsc aferiy@IP_DEL_ESP:3493 ups.status
upsc aferiy@IP_DEL_ESP:3493 driver.state
```

El servidor admite hasta ocho sesiones IPv4. Para añadir clientes, repite una entrada de `aferiy_nut.clients` con su propia IP, usuario único y contraseña de 20 a 64 caracteres alfanuméricos, puntos, guiones o guiones bajos. Para mostrar su conexión, duplica el sensor que llama a `connected_user` y cambia el usuario.

**Usa una red de confianza.** Las consultas desde IP autorizadas no requieren contraseña. El inicio de sesión de `upsmon` comprueba la IP y las credenciales, que viajan sin TLS. Restringe el puerto TCP 3493 y no lo expongas a Internet.

## Estado y límites

- `OL` indica red eléctrica y `OB` funcionamiento en batería. La autonomía de la estación se publica en segundos durante la descarga.
- Antes de la primera muestra válida se devuelve `DATA-STALE`. Si se pierde BLE, pasan 20 segundos sin muestras completas o las lecturas son incoherentes, se conserva el último `OL` u `OB`, se retiran las mediciones y `driver.state` pasa a `stale`. Una desconexión prolongada impide detectar el agotamiento real.
- Los controles de ESPHome ajustan la carga crítica, la autonomía crítica y el tiempo de confirmación. Basta alcanzar uno de los dos umbrales en batería durante el intervalo configurado. Los ajustes guardados prevalecen sobre los valores iniciales.
- **La señal de batería baja está desactivada** con `enable_low_battery: false`. Si se habilita, se anuncia `LB` al confirmar el umbral. El servidor no admite modo primario, apagado forzado ni control de la estación. Revisa las políticas de tus clientes antes de conectarlos, especialmente [DEADTIME](https://networkupstools.org/docs/man/upsmon.conf.html). Pueden iniciar un apagado por pérdida de comunicación aunque el ESP no emita `LB`.
