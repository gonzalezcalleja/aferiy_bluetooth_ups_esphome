# Fork integrado de esphome-p180

Este directorio contiene la adaptación para ESPHome de [ulope/esphome-p180](https://github.com/ulope/esphome-p180/tree/2950cc7b33b149a21e6e97f937ac03e5bd9950d5), de **Ulrich Petri (ulope) y colaboradores**. La base exacta es `2950cc7b33b149a21e6e97f937ac03e5bd9950d5`. El [commit de importación](https://github.com/gonzalezcalleja/aferiy_bluetooth_ups_esphome/commit/6f80317099762de52c35573cef15de481ef79df1) conserva la revisión íntegra antes de nuestras modificaciones.

El [README original](README.upstream.md#credits) atribuye el trabajo inicial sobre la P180 a [enelson493/esphome-p180](https://github.com/enelson493/esphome-p180) y reconoce las aportaciones de [Ylianst/ESP-FBot](https://github.com/Ylianst/ESP-FBot) y [olofd/kraftverk](https://github.com/olofd/kraftverk) al protocolo. Conservamos el [mapa de registros](REGISTERS.md) y la [herramienta de comparación](tools/regdiff.py) de esa revisión.

## Qué añade este fork

El componente original lee el estado y los ajustes de la estación por BLE. La configuración principal de este repositorio amplía esa base para la **AFERIY P180 de 230 V**. La compatibilidad de las escrituras con otras variantes, incluida la P180 Pro, no está verificada.

| Archivo | Funcionalidad añadida |
| --- | --- |
| [ble_health.h](components/p180/ble_health.h) | Edad de los datos, latencia, consultas sin respuesta, errores de CRC, tramas incompletas y reconexiones. Solo un bloque de estado completo y válido renueva la telemetría. |
| [h27_limit.h](components/p180/h27_limit.h) | Límite de carga AC del 60 al 100 % en pasos de un punto. Compara H27 antes del envío y verifica el valor leído después. |
| [rack_modes.h](components/p180/rack_modes.h) | Carga silenciosa y ECO experimental. Limita la escritura al bit 6 o 13 de R75. Exige red y salida AC válidas, conserva el bit de salida AC y rechaza el apagado remoto. |
| [p180.cpp](components/p180/p180.cpp) y [p180.h](components/p180/p180.h) | Integración de los controles con el sondeo BLE, invalidación de datos obsoletos y exclusión mutua entre el ajuste H27 y los modos R75. |

## Uso y límites

Usa [aferiy.yaml](../aferiy.yaml) y sigue la [guía principal](../README.md). La configuración carga el componente local y expone las propuestas, confirmaciones, lecturas reales y resultados mediante la API de ESPHome. El [servidor NUT](../components/aferiy_nut/) es un componente aparte. Los clientes NUT no pueden modificar la estación.

- Seleccionar una propuesta no transmite la orden. Hay que pulsar su botón de confirmación en 60 segundos. Las propuestas caducan y no se restauran al reiniciar.
- Si cambia el registro antes del envío, se cancela la operación. Si la verificación falla, comprueba el estado real antes de repetir. No hay reintentos automáticos de escritura.
- La protección de R75 limita los bytes transmitidos. No garantiza una conmutación sin interrupciones del inversor. Prueba los modos con una carga no crítica. ECO puede reducir la reserva disponible.
- [example-discovery.yaml](example-discovery.yaml) usa este componente local y solo expone funciones de lectura. El [README histórico](README.upstream.md) describe la revisión original, incluidas sus restricciones y su configuración remota.

## Comparar con el original

Desde la raíz del repositorio puedes revisar únicamente los cambios del componente con este comando.

```sh
git diff 6f80317099762de52c35573cef15de481ef79df1 HEAD -- esphome-p180/components/p180
```
