<!-- SPDX-License-Identifier: MIT -->
# Contexto reutilizable para una conversación nueva o agentes de programación

Este archivo es un **handoff de ingeniería**: antes de cambiar código, lee también `AGENTS.md`, `FORKING.md`, `HK6B_README.md` y `docs/HK6B_INSTALL_WINDOWS.md`. Las reglas de seguridad/licencia de RadioFoundry upstream siguen vigentes.

## Identidad y estado actual

- Proyecto local: `C:\DM32UV\RadioFoundry-HK6B`. Modelo compatible declarado: `dm32`, Baofeng DM-32UV, pantalla color aprox. 240×320.
- Base Git indicada por el usuario en la compilación: `2093f64e` (imagen informa `2093f64e-dirty` antes de guardar las modificaciones como commit).
- Nombre de versión funcional: **HK6B-V03E**. La referencia probada físicamente es el binario del propietario en su paquete privado, SHA256 `DA6183D3DF5E2E145F18FC8451AEFEE2C66831AAF55DFCB930A52C51988FFA7B`.
- El código del repositorio, cuando se publique el commit, incorpora directamente las modificaciones, NO requiere aplicar parches antiguos V01–V03E.

## Funciones comprobadas

1. Audio de RX con aumento caracterizado como +6 dB en el equipo del propietario.
2. UI RX NXDN reorganizada: muestra ID como respaldo y alias como dato principal tras recibir OAA. Se ha comprobado en hardware real la transición ID → alias.
3. NXDN96 y recepción en la configuración actual del equipo; no modificar ni publicar valores operativos de canales, claves ni codeplugs.
4. RadioFoundry ha conservado su funcionalidad principal. Dual Watch existe, pero **no atribuir una validación de alias dual que no se realizó**.

## Código a consultar para V03E

- `core/nxdn/nxdn_call.c`, `core/nxdn/nxdn.h`: reconstrucción de fragmentos OAA y estado de llamada.
- `core/nxdn/nxdn_engine.c`: alcance de grupo/RAN y estado del receptor.
- `core/radio/radio_nxdn.c`, `core/radio/radio_nxdn.h`: transferencia de alias hacia la vista radio.
- `core/ui/ui_screens.c`: presentación gráfica en modo individual/dual.
- `core/dmr/ambe/ambeVoice.c`, `core/dmr/ambe/ambeVoice.h`, `tests/host/ambeVoiceTest.c`: cambios históricos del audio.
- `tests/host/nxdnTest.c`: pruebas relacionadas con NXDN.

## Límites conocidos; no inventar avances

- Alias OAA se ha observado en **una** unidad física; CRC propietario interno no se declaró plenamente validado. La aceptación se basa en señalización y el contexto de llamada que el firmware ya selecciona.
- No hay historial NXDN ni base de datos persistente de alias implementados en V03E.
- La memoria de DM-32UV está muy ajustada: en una compilación V03D previa se midió RAM 206768/211456 B (97,78%); volver a medir V03E en cada compilación. No se debe extrapolar el valor exacto.
- La reconstrucción no es descifrado de voz ni altera la seguridad de comunicaciones.
- Nunca publicar claves, códigos de programación, audios de conversaciones, datos personales, código de fabricante ni binarios con códec integrado.

## Herramientas, compilación y verificación

Contenedor confirmado por el usuario:

```powershell
docker run --rm -v "${PWD}:/work" -w /work ghcr.io/radiofoundry/rfoundry-csky-gcc14:20261011b make -j4 BOARD=dm32 CONFIG_LANG_DEFAULT_ES=y RFOUNDRY_PRESET=full
```

La imagen flasheable se genera como `build/dm32/rfoundry_dm32_codec.bin` cuando el archivo de códec original autorizado está localmente en `codecs/` y es reconocido. No confundir `rfoundry_dm32.bin` (sin códec) con el binario integrado. El hash de una nueva compilación puede variar.

## Próximos trabajos recomendados

- V04: historial NXDN aislado de historial DMR, mostrando alias/ID/TG/tiempo, con RAM mínima.
- Comprobar la presentación de alias durante Dual Watch y limpiar referencias al cambiar de transmisor/grupo/RAN.
- Tests con señalización legítima de laboratorio (evitar material de terceros y nunca alterar motor de privacidad).
- Automatización de builds en GitHub Actions **sin el códec**; no usar secretos para subir imágenes de fabricante.

## Instrucción para otro asistente

"Lee y respeta este archivo antes de analizar el proyecto. Comprueba el `git log`, `git status`, `git remote -v` y los archivos reales. Mantén V03E como checkpoint funcional y no reemplaces código probado por simulaciones. No supongas que puedes acceder al BIN propietario desde GitHub; pide el paquete privado solo si realmente necesitas flashear. Al proponer cambios, entrega diff reproducible, pruebas negativas y reversión."
