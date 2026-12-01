<!-- SPDX-License-Identifier: MIT -->
# Contexto de ingeniería HK6B — V06 P121

Actualizado: 2026-12-01. Leer también AGENTS.md, FORKING.md, HK6B_README.md y docs/HK6B_INSTALL_WINDOWS.md. Preservar licencias upstream.

## Línea base y método de trabajo

- Modelo dm32, Baofeng DM-32UV. Rama acumulativa única: hk6b-v06-p119-a.
- Commit de firmware P121: 904bf095b1330eefce82692b9e08853d7fe29616; P120-C se conserva como recuperación.
- Compilación local con Docker C-SKY GCC14, imagen ghcr.io/radiofoundry/rfoundry-csky-gcc14:20261011b.
- BIN de aplicación físicamente probado: 775156 B, SHA256 67813eca7d7f4caa0b37d2446b86a44ac8d1328f4a83b6a598a3c7de086fc703.
- No crear ramas o copias de desarrollo paralelas. Mantener el radio operativo mientras se trabaja; programar solo para pruebas autorizadas, sin interrumpir un iGate en servicio.
- Antes de editar: verificar rama, HEAD, remoto y diferencias reales. CRLF puede producir ruido; no usar git add . ni reset/clean destructivos. Publicar solo archivos revisados. Git de Windows funcionó cuando WSL no pudo conectar por HTTPS.

## Mapa del código

- core/nxdn/nxdn_call.c, nxdn_engine.c, core/radio/radio_nxdn.c: señalización, alias y estado de llamada.
- core/ui/ui_screens.c y ui_app.c: interfaz e historial NXDN acotado a tres interlocutores.
- core/air/air_softmodem.c: filtro 4 y Q112 solo para perfil RRC de 2400 símbolos/s, cuatro niveles y desviación exterior 1050 Hz.
- core/nxdn/nxdn_rx.c: COAST_FRAMES=8, LICH_INNER_MAX=1, lost_frames=5. No relajar CRC ni controles de acceso.
- core/aprs/aprs.h, aprs_ax25.c, core/ui/ui_aprs.c y traducciones: región UHF 433775000 Hz.
- Privacidad por canal: consultar HK6B-V05-P115.md y código vigente; no incorporar claves de laboratorio al repositorio.

## Evidencia y límites

Consultar docs/HK6B_VERSIONES.md y docs/HK6B_NXDN_RX.md. P121 funciona en una unidad física según el propietario. No afirmar mejora cuantificada de sensibilidad, regresión completa, alias dual ni entrega APRS-IS sin pruebas. RAM enlazada 207008/211456 B; medir de nuevo con cada build. El hash de una recompilación puede variar por metadatos.

No publicar firmware propietario, códecs, claves, codeplugs, audios, calibraciones ni volcados. Usar señales propias/autorizadas de laboratorio. P121 de identidad y atribución parte de esta misma rama y fue compilado y programado con CRC correcto; funcionamiento reportado; consultar docs/HK6B_LICENCIAS.md. El radio ejecuta P121; conservar checkpoints privados y documentar pruebas positivas, negativas y reversión.

P121 incluye identidad de arranque en core/ui/ui_screens.c (ui_draw_splash): marca vectorial HK6B sin bitmap, crédito upstream cuando cabe, conserva las dos líneas CPS y pie de versión. Compilación correcta; pendiente validar todas las geometrías y regresión integral. Preferir --rfoundry-enter con el radio operativo; método verificado en P121.
