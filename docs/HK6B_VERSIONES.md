<!-- SPDX-License-Identifier: MIT -->
# Registro de versiones HK6B

| Versión | Característica | Evidencia / límites |
| --- | --- | --- |
| V01 | Ajuste de volumen recepción | Probado en dispositivo por usuario |
| V02 | Base visual | Modificación visual inicial |
| V03C | Nueva pantalla RX | Compilada y probada físicamente; alias todavía ficticio en simulador |
| V03D | Integración experimental OAA | Compilada por usuario; banco sintético, con restricciones de laboratorio |
| **V03E** | Alias NXDN OAA en pantalla | **Confirmado en una unidad real**; ID inicial reemplazado por alias sobre la llamada admitida |
| V04 | Historial/caché de alias | **No implementado** |

Fuente de verdad: archivos C versionados más el historial Git. La imagen `2093f64e-dirty` se refería al árbol de trabajo no confirmado; el primer commit privado de este fork incorpora los cambios.

El binario V03E probado por usuario debe preservarse fuera de GitHub, SHA256:

`DA6183D3DF5E2E145F18FC8451AEFEE2C66831AAF55DFCB930A52C51988FFA7B`

No comprometas las rutas `codecs`, `stock`, `build`, `.wav`, `.key`, codeplugs, datos de pruebas reales ni archivos de fábrica. El origen y licencias del proyecto se documentan en `LICENSE`, `FORKING.md` y `LICENSES/`.
