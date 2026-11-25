<!-- SPDX-License-Identifier: MIT -->
# HK6B RadioFoundry DM-32UV — contexto de ingeniería acumulativo

Este handoff debe leerse antes de modificar el proyecto. También revisar `AGENTS.md`, `FORKING.md`, `HK6B_README.md`, `docs/dm32/HK6B_INSTALL_WINDOWS.md` y `docs/dm32/HK6B_VERSIONES.md`. Respetar las reglas y licencias de RadioFoundry upstream.

## Identidad y estado

- Equipo de referencia: Baofeng DM-32UV, placa `dm32`, pantalla color 240×320.
- Repositorio: `thediex/HK6B-RadioFoundry-DM32UV`.
- Rama funcional acumulativa revisada: `hk6b-v05-p117`.
- Commit P117: `5a666b04a346f113c7f6f8d59886a6a54a2e2a4f`.
- El propietario confirma expresamente que las funciones acumuladas hasta P117 funcionan en su radio y han sido comprobadas físicamente.
- La rama de documentación `hk6b-v05-p117-docs-audit` se usa para corregir el registro y el handoff sin tocar la lógica funcional.

## Regla esencial: evolución acumulativa

P117 NO es una implementación aislada. Es la continuación del trabajo previo y debe conservarlo:

1. V01: ajuste de volumen RX.
2. V02/V03C: evolución visual y pantalla de recepción.
3. V03D: integración de señalización OAA.
4. V03E: alias NXDN recibido por OAA; se presenta el ID inicialmente y luego el alias, conservando el ID como referencia.
5. V04: historial NXDN independiente con los tres interlocutores más recientes, alias/ID, destino y antigüedad; deduplicación de una llamada continua.
6. P111: protecciones de privacidad TX y aplicación diferida de cambios.
7. P113: selección de Motorola Basic Privacy Global/Off/ranuras 1–4.
8. P115: selección de ranura BP por canal y edición/persistencia de ranuras en el radio.
9. P116: edición en el equipo de la asociación BP por canal y ranura, advertencia de clave compartida y persistencia tras confirmar.
10. P117: protocolo CPS Web Serial para leer/modificar las cuatro claves BP, con confirmación y relectura, y panel CPS independiente.

P116 es una etapa funcional incluida en la evolución P115→P117; no existe como commit separado en la comparación Git disponible. No crear una historia Git ficticia para P116.

## Validación física comunicada por el propietario

El propietario confirma que las funciones acumuladas están funcionando en su DM-32UV. Esta es evidencia de uso físico reportada directamente por el operador. Mantener esa afirmación en la documentación; no degradarla a «solo simulada» ni declarar funciones pendientes basándose únicamente en textos históricos desactualizados.

Separar cuidadosamente:
- Validación física comunicada por el propietario.
- Pruebas automatizadas host/SIL/UI simulator.
- Pruebas HIL registradas en el repositorio.
- Aspectos no cubiertos por una prueba automatizada concreta.

No inventar resultados, fechas, equipos adicionales ni matrices de prueba que no estén registradas.

## NXDN, OAA e historial

Archivos principales:
- `core/nxdn/nxdn_call.c`, `core/nxdn/nxdn.h`: recepción y reconstrucción de OAA.
- `core/radio/radio_nxdn.c`, `core/radio/radio_nxdn.h`: estado NXDN, ID origen/destino y alias.
- `core/ui/ui_app.c`: historial RAM de tres entradas, deduplicación y actualización de alias.
- `core/ui/ui_screens.h`: `UI_NXDN_HISTORY_MAX 3` y estructura del historial.
- `core/ui/ui_screens.c`: presentación de llamada, alias/ID, TG/ID destino y antigüedad.

La lógica existente restringe la presentación/aceptación del alias al contexto de llamada configurado en el código (grupo/RAN y demás condiciones). No relajar esos controles sin una razón técnica demostrada. El historial es RAM y no debe describirse como persistente después del apagado.

## Motorola Basic Privacy P115–P117

Archivos principales:
- `core/radio/hk6b_privacy_cache.h`
- `core/radio/hk6b_privacy_effective.h`
- `core/radio/hk6b_privacy_guard.h`
- `core/radio/hk6b_privacy_kv.h`
- `core/radio/hk6b_privacy_map_edit.h`
- `core/radio/radio_sm.c`
- `core/settings/settings.c`, `core/settings/settings.h`
- `core/ui/ui_menus.c`, `core/ui/ui_svc.h`, `core/ui/ui_svc_radio.c`, `core/ui/ui_svc_storage.c`, `core/ui/ui_svc_stub.c`
- `core/debuglink/debuglink.c`, `core/debuglink/debuglink_proto.h`
- CPS web generado: `cps-web/codeplug/index.html`; fuentes: `site/static/js/`.

La privacidad básica Motorola no equivale a cifrado moderno. No publicar claves, codeplugs ni valores privados.

## Comparación Git V04→P117

- V04: `fba3d2e684d439ddda831092207304a157f79ac6`.
- P115: `15febb409ef51de17a2449d4e9e9dd9f84d683c5`.
- P117: `5a666b04a346f113c7f6f8d59886a6a54a2e2a4f`.
- Dos commits después de V04.
- 300 rutas modificadas: 289 añadidas, 11 modificadas, cero eliminadas.
- 152.323 líneas añadidas y 52 eliminadas. El volumen incluye una gran cantidad de datos/documentación y archivos generados del CPS web; no confundirlo con código C nuevo.
- Cambios funcionales de privacidad: cinco nuevos encabezados `hk6b_privacy_*.h`; modificaciones de `radio_sm.c`, settings, menús UI, almacenamiento, servicios UI y DebugLink.
- CPS web independiente incorporado bajo `cps-web/`.

## Reglas de preservación y trabajo

- P117 es el punto acumulativo actual. No reintroducir versiones anteriores encima de él ni retirar funciones heredadas.
- No modificar código probado para corregir exclusivamente documentación.
- Antes de cualquier cambio funcional: revisar diff, estado Git, dependencias y puntos de recuperación; cambios pequeños y reversibles.
- Mantener los binarios y datos personales fuera del repositorio: firmware de fábrica, BIN con códec, codeplugs, claves, WAV, respaldos y datos reales.
- El binario V03E histórico validado se conserva fuera del repositorio; SHA256: `DA6183D3DF5E2E145F18FC8451AEFEE2C66831AAF55DFCB930A52C51988FFA7B`.
- V04 se conserva como referencia Git `fba3d2e684d439ddda831092207304a157f79ac6`. El paquete de V04 reportó BIN validado SHA256 `00AB6E10...3464217B`; obtener el hash completo del paquete local antes de usarlo como verificación criptográfica.
- No asumir que GitHub contiene firmware con códec o respaldos privados.

## Próximo paso técnico

Conservar P117 como base funcional. La auditoría de diferencias V04→P117 debe servir como inventario y mapa de regresión, no como motivo para reescribir NXDN o Motorola BP. Las siguientes modificaciones deben partir de la rama acumulativa actual y conservar todos sus hitos.
