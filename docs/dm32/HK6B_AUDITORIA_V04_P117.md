<!-- SPDX-License-Identifier: MIT -->
# Auditoría acumulativa de diferencias HK6B: V04 → P117

Fecha de revisión: 2026-11-24  
Repositorio: `thediex/HK6B-RadioFoundry-DM32UV`  
Base: V04 `fba3d2e684d439ddda831092207304a157f79ac6`  
Destino: P117 `5a666b04a346f113c7f6f8d59886a6a54a2e2a4f`

## 1. Resultado ejecutivo

P117 es una continuación acumulativa de V04. El historial Git muestra dos commits posteriores a V04: P115 y P117. El hito P116 está descrito como una etapa funcional dentro de esa evolución, pero no aparece como commit independiente en el intervalo comparado.

| Métrica Git | Resultado |
|---|---:|
| Commits posteriores a V04 | 2 |
| Rutas cambiadas | 300 |
| Archivos añadidos | 289 |
| Archivos modificados | 11 |
| Archivos eliminados | 0 |
| Líneas añadidas | 152.323 |
| Líneas eliminadas | 52 |

El volumen de líneas está dominado por el sitio/CPS web estático, datos y documentación generados. No equivale a 152.323 líneas nuevas de lógica de firmware.

El propietario confirma que las funciones acumuladas hasta P117 funcionan en su DM-32UV y han sido comprobadas físicamente. Esta confirmación se registra como evidencia del operador y se distingue de las pruebas automatizadas del repositorio.

## 2. Secuencia Git

| Orden | Commit | Descripción |
|---|---|---|
| Base | `fba3d2e684d439ddda831092207304a157f79ac6` | V04 |
| 1 | `15febb409ef51de17a2449d4e9e9dd9f84d683c5` | HK6B V05 P115: Motorola BP por canal, CPS y pruebas |
| 2 | `5a666b04a346f113c7f6f8d59886a6a54a2e2a4f` | HK6B P117: firmware, CPS web y protocolo BP |

Comparación: [V04...P117 en GitHub](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/compare/fba3d2e684d439ddda831092207304a157f79ac6...5a666b04a346f113c7f6f8d59886a6a54a2e2a4f).

## 3. Inventario funcional acumulado

### 3.1 NXDN/OAA heredado de V03E

- Recepción y reconstrucción de alias OAA.
- Transferencia del alias desde el motor NXDN a la vista de radio.
- Presentación de ID como dato inicial/respaldo y alias como nombre principal cuando está disponible.
- Conservación de contexto de llamada y restricciones de grupo/RAN presentes en el código.

Archivos principales: `core/nxdn/nxdn_call.c`, `core/nxdn/nxdn.h`, `core/radio/radio_nxdn.c`, `core/radio/radio_nxdn.h`, `core/ui/ui_screens.c`.

### 3.2 Historial independiente de V04

El código P117 conserva:
- Capacidad máxima de tres registros: `UI_NXDN_HISTORY_MAX 3`.
- ID origen, ID destino, alias, tipo de llamada y marca de tiempo.
- Deduplicación de la llamada que continúa con el mismo origen/destino/tipo.
- Actualización del alias del último registro cuando llega el dato.
- Presentación de historial reciente cuando no hay llamada activa y de interlocutores anteriores durante una llamada.

Archivos: `core/ui/ui_app.c`, `core/ui/ui_screens.h`, `core/ui/ui_screens.c`.

El historial es RAM; no describirlo como persistente después del apagado.

### 3.3 Motorola Basic Privacy P111/P113/P115/P116/P117

Nuevas unidades de código introducidas en el tramo comparado:
- `core/radio/hk6b_privacy_cache.h`
- `core/radio/hk6b_privacy_effective.h`
- `core/radio/hk6b_privacy_guard.h`
- `core/radio/hk6b_privacy_kv.h`
- `core/radio/hk6b_privacy_map_edit.h`

Archivos existentes modificados:
- `core/radio/radio_sm.c`
- `core/settings/settings.c`, `core/settings/settings.h`
- `core/ui/ui_menus.c`, `core/ui/ui_svc.h`, `core/ui/ui_svc_radio.c`, `core/ui/ui_svc_storage.c`, `core/ui/ui_svc_stub.c`
- `core/debuglink/debuglink.c`, `core/debuglink/debuglink_proto.h`

La evolución incorpora selección de privacidad básica por canal/ranura, edición de ranuras y persistencia, así como soporte de lectura/escritura desde el CPS. El detalle por hito se conserva en `HK6B-V05-P115.md`, `HK6B-V05-P116.md` y `HK6B-V05-P117.md`.

### 3.4 CPS web independiente

El commit P117 añade `cps-web/`, incluyendo la página `cps-web/codeplug/index.html`, recursos y documentación del CPS. Las fuentes editables del CPS se mantienen en `site/static/js/`; el sitio generado no sustituye a las fuentes.

## 4. Cambios no funcionales y volumen generado

Las 300 rutas comparadas incluyen un volumen importante de contenido web estático, datos JSON de radios/placas/pantallas/características y documentación del sitio. Por ello, las estadísticas brutas de líneas deben interpretarse por tipo de archivo y no como tamaño del cambio en el firmware C.

## 5. Matriz de validación

| Área | Evidencia del código | Validación física |
|---|---|---|
| NXDN/OAA y alias | Motor, vista radio y UI | Confirmada por el propietario |
| Historial NXDN de tres entradas | Estado UI, actualización y renderizado | Confirmada por el propietario |
| Motorola BP por canal/ranura | Núcleo de radio, ajustes, menú y persistencia | Confirmada por el propietario |
| CPS Web Serial BP | Protocolo DebugLink y CPS web | Confirmada por el propietario |
| Integración acumulativa P117 | Código heredado y commits P115/P117 | Confirmada por el propietario |

La tabla refleja la declaración explícita del propietario sobre su radio. No afirma que cada combinación posible haya sido cubierta por una prueba HIL automatizada.

## 6. Invariantes para futuras modificaciones

1. No eliminar ni reescribir la recepción OAA, el alias NXDN ni el historial de tres interlocutores como parte de cambios de BP.
2. No tratar P117 como una rama nueva sin la funcionalidad V03E/V04.
3. Preservar la relación canal→ranura BP, los mecanismos de protección y persistencia.
4. Mantener CPS web generado sincronizado con sus fuentes, sin editar solo el archivo generado cuando la fuente está disponible.
5. No almacenar ni publicar claves reales, codeplugs, binarios con códec, firmware de fábrica o respaldos privados.
6. Ante una futura modificación funcional, crear una rama desde P117, registrar el diff y ejecutar regresión antes de considerar el resultado un nuevo hito.
7. La documentación puede corregirse sin recompilar ni reflashear el radio.

## 7. Conclusión

El historial Git demuestra que P117 se construyó sobre V04 mediante dos commits y que no eliminó rutas en ese intervalo. El inventario del código confirma que las funciones NXDN/OAA y el historial V04 conviven con la incorporación de Motorola Basic Privacy y el CPS independiente. La validación física acumulativa está confirmada por el propietario. La siguiente evolución debe partir de P117, preservando todos los componentes existentes.


## 8. Pruebas de regresión HK6B y alcance de CI

Se añadió `tests/host/hk6bPrivacyMapTest.c` y se registró en `tests/host/Makefile`. La prueba cubre los helpers independientes de la personalización:

- Parser del mapa: versión, tamaño, límites de canal, ranuras válidas, duplicados y entradas truncadas.
- Editor: insertar, actualizar, borrar, compactar, capacidad máxima y garantía de no modificar el mapa ante errores.
- Caché: lectura inicial, reutilización por serial, invalidación, registro malformado, ausencia de registro y reset.
- Guardia de aplicación diferida: estado completamente inactivo y bloqueo individual por PTT, DMR keyed, TX sin PTT, hotspot, SFR, trunking, datos, roaming y emergencia.

La prueba no modifica el firmware ni sus algoritmos; agrega cobertura host de los componentes HK6B existentes. No reemplaza las pruebas físicas del operador.

### Ejecución CI

El workflow `.github/workflows/pr-tests.yml` clasifica los cambios de `tests/host/` como cambios de código/pruebas. Por eso, el PR ejecuta:

- `unit tests`: cobertura host bajo ASan/UBSan, herramientas bench y galería UI.
- `firmware (Arm)` y `firmware (C-SKY)`: compilación y comprobaciones de tamaño.
- `checks`: controles Python/licencias y generación del manual PDF por los cambios documentales.

El run más reciente observado es `45513688702` y estaba en ejecución al cerrar esta revisión. No se declara aprobado hasta que GitHub publique el resultado final de cada job. Los runs anteriores fueron cancelados al llegar nuevos commits al PR y no se consideran resultados válidos de regresión.

La CI verifica compilación/pruebas host y builds de firmware; no instala ni prueba el binario en el DM-32UV físico.


## 9. Hallazgo de integración detectado por CI y corrección

La primera ejecución completa de CI identificó un error real de integración que impedía compilar múltiples objetivos: `core/radio/hk6b_privacy_effective.h` incluía `radio/hk6b_privacy_slots.h`, pero ese encabezado no existía en la rama base P117. El error se reprodujo en los objetivos ARM, C-SKY y pruebas host que compilan el núcleo de radio. Por tanto, no era un fallo causado por la nueva prueba host.

Se añadió `core/radio/hk6b_privacy_slots.h` con el helper de resolución que faltaba, respetando el contrato documentado en `settings.h`:
- Canales 1..1024; ranura 1..4 selecciona una clave almacenada.
- Ranura 255 representa privacidad explícitamente desactivada.
- Sin asociación válida, devuelve 0 y conserva el comportamiento global.
- VFO, contextos no DMR, canal 0 y puntero nulo no aplican override.
- El helper es de solo lectura.

La prueba host ahora incluye casos de esta función, además de parser/editor/caché/guardia. Esta corrección sí toca un encabezado de código compartido; no modifica algoritmos criptográficos, NXDN/OAA ni archivos de firmware generado. La validación definitiva queda condicionada a una ejecución CI sobre el último SHA de la rama.
