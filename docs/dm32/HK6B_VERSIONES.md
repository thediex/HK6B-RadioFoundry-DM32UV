<!-- SPDX-License-Identifier: MIT -->
# Registro acumulativo de versiones HK6B

Este registro describe la evolución **acumulativa** del firmware personalizado para el Baofeng DM-32UV. Cada hito parte del anterior y conserva sus funciones, salvo que una nota indique expresamente lo contrario. El operador confirma que las funciones acumuladas descritas hasta P117 están funcionando en su radio y han sido comprobadas físicamente.

## Línea de evolución

| Hito | Incorporación | Estado físico reportado |
|---|---|---|
| V01 | Ajuste del volumen de recepción | Probado |
| V02 | Base visual y ajustes de interfaz | Incorporado en la línea posterior |
| V03C | Nueva presentación de recepción | Compilado y probado |
| V03D | Integración experimental de reconstrucción OAA | Integrado en la evolución |
| **V03E** | Recepción de alias NXDN OAA: muestra inicialmente el ID y después el alias recibido | **Probado físicamente** |
| **V04** | Historial NXDN independiente: conserva los tres interlocutores más recientes, alias/ID, destino y antigüedad; evita duplicar una llamada continua | **Probado físicamente** |
| P111 | Protección de privacidad TX y aplicación diferida de cambios | Integrado en P115/P117 |
| P113 | Selector Motorola Basic Privacy: Global, desactivada y ranuras 1–4 | Integrado en P115/P117 |
| **P115** | Asociación por canal a una de cuatro ranuras BP y edición/persistencia de claves desde el radio | **Probado físicamente** |
| **P116** | Edición de asociación BP por canal y ranura desde el radio, advertencia de clave compartida y persistencia tras confirmar | **Probado físicamente** |
| **P117** | Protocolo CPS Web Serial para consultar y modificar las cuatro claves BP, confirmación y relectura; panel CPS independiente | **Probado físicamente por el operador** |

P116 es un hito funcional documentado dentro de la evolución P115→P117; no aparece como commit independiente en el historial Git comparado. No debe interpretarse como una rama que sustituya V04 o P115.

## Puntos Git de referencia

| Referencia | Commit |
|---|---|
| V04 | `fba3d2e684d439ddda831092207304a157f79ac6` |
| P115 | `15febb409ef51de17a2449d4e9e9dd9f84d683c5` |
| P117 | `5a666b04a346f113c7f6f8d59886a6a54a2e2a4f` |

Comparación Git V04→P117: 2 commits posteriores, 300 rutas cambiadas (289 añadidas, 11 modificadas, ninguna eliminada), 152.323 líneas añadidas y 52 eliminadas. El volumen está dominado por el CPS web estático y sus datos/documentación generados; no representa 152 mil líneas nuevas de lógica de firmware.

## Validación y alcance de la evidencia

- El operador confirma que la evolución acumulada funciona en su DM-32UV y que los hitos descritos han sido comprobados en el equipo.
- Esta confirmación física del propietario es distinta de las pruebas automatizadas, host, simulador o HIL que puedan existir en el repositorio.
- Los resultados automatizados documentan lo que ejecutaron esas pruebas; no sustituyen ni contradicen la validación física comunicada por el operador.
- No se debe describir V04 como «no implementado»: el historial NXDN está presente en P117 y forma parte de la línea acumulativa.
- No se debe describir P117 como un paquete aislado de Motorola BP: contiene también las funciones heredadas de V03E/V04 y las etapas P111/P113/P115/P116.

## Evidencia de código para NXDN V03E/V04

- `core/nxdn/nxdn_call.c`, `core/nxdn/nxdn.h`: recepción/reconstrucción de señalización OAA.
- `core/radio/radio_nxdn.c`, `core/radio/radio_nxdn.h`: transferencia de los datos de llamada y alias a la vista de radio.
- `core/ui/ui_app.c`: historial RAM de hasta tres llamadas, deduplicación y actualización de alias.
- `core/ui/ui_screens.h`: estructura y capacidad del historial.
- `core/ui/ui_screens.c`: tarjeta de llamada, alias/ID, TG o llamada individual y antigüedad del historial.

## Evidencia de código para Motorola Basic Privacy P115–P117

- `core/radio/hk6b_privacy_cache.h`
- `core/radio/hk6b_privacy_effective.h`
- `core/radio/hk6b_privacy_guard.h`
- `core/radio/hk6b_privacy_kv.h`
- `core/radio/hk6b_privacy_map_edit.h`
- `core/radio/radio_sm.c`
- `core/settings/settings.c`, `core/settings/settings.h`
- `core/ui/ui_menus.c`, `core/ui/ui_svc.h`, `core/ui/ui_svc_radio.c`, `core/ui/ui_svc_storage.c`, `core/ui/ui_svc_stub.c`
- `core/debuglink/debuglink.c`, `core/debuglink/debuglink_proto.h`
- CPS web: `cps-web/codeplug/index.html`; fuentes del editor en `site/static/js/`.

## Preservación y reglas de trabajo

- Mantener V03E y V04 como hitos funcionales históricos; no reemplazar su evidencia por resultados de simulador.
- P117 es acumulativo. No retirar código NXDN/OAA, historial, UI, privacidad por canal, persistencia ni CPS al continuar.
- No modificar lógica funcional probada en una tarea exclusivamente documental.
- Mantener fuera del repositorio público/compartido los BIN con códec, firmware de fábrica, codeplugs personales, claves, WAV, respaldos y datos reales.
- Motorola Basic Privacy es privacidad básica y no equivale a cifrado moderno.
