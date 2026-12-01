<!-- SPDX-License-Identifier: MIT -->
# Registro acumulativo de versiones HK6B

Actualizado: 2026-12-01.

| Versión | Cambio | Evidencia / límites |
| --- | --- | --- |
| V01 | Volumen RX | Probado por propietario |
| V02/V03C | Interfaz RX | Compilada y probada; alias inicial en simulador |
| V03D | Integración OAA experimental | Banco sintético |
| V03E | Alias NXDN OAA | Transición ID a alias observada en hardware |
| V04 | Historial NXDN de tres interlocutores | Validación física reportada; no implica caché persistente |
| V05 P111/P113/P115 | Privacidad por canal, selector CPS y ranuras | Ver referencia histórica HK6B-V05-P115.md |
| P117 | Consolidación firmware, CPS y documentación | Commit 5a666b04 |
| V06 P118-A | Región APRS UHF 433.775 MHz | Compilación y envío RF reportados; entrega APRS-IS no confirmada |
| P119 | Filtro NXDN 4800 de 4 muestras y Q112 | Pruebas host; mejora física por sí sola no apreciable |
| P120-A | COAST_FRAMES 2 a 4 | Mejora física considerable reportada |
| P120-B | COAST_FRAMES 4 a 6 | Mejora adicional reportada |
| P120-C | COAST_FRAMES 6 a 8 | Funcionamiento confirmado por propietario; regresión completa pendiente |
| P121 | Identidad HK6B, marca de arranque, mantenedor, avisos de autoría y guía de distribución | Compilación y programación verificadas; funcionamiento confirmado por propietario; regresión integral pendiente |

P120-C reúne los cambios P118–P120 en el commit [12ed090f](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/commit/12ed090f0735747fe595fc194e9a864df3ec49ce).

## Referencias de recuperación privadas

V03E: SHA256 DA6183D3DF5E2E145F18FC8451AEFEE2C66831AAF55DFCB930A52C51988FFA7B.

P120-C: aplicación de 775664 B, SHA256 75ed2a0fd21797df2fd12d27012f69a4ee1f376e6a0e8ddd09553dc9b3c1f8b3. Verificación de programación CRC correcta, tres sectores escritos y 187 sin cambio, ocho segundos, salida 0.

P121: aplicación 775156 B, SHA256 67813eca7d7f4caa0b37d2446b86a44ac8d1328f4a83b6a598a3c7de086fc703. FLASH 775152 B (86,02%), RAM 207008/211456 B (97,90%), MODEM_BSS 6144/12128 B. Stub v7, entrada desde firmware operativo, 190 sectores escritos, CRC correcto, 77 s, reset enviado, salida 0. El propietario confirmó funcionamiento. Respaldo P120-C 6/6 y P121 8/8 verificados. Build marcado dirty; sin diferencias reales detectadas fuera de submódulos.

Conservar respaldos fuera de GitHub. No publicar códecs, stock, build, WAV privados, claves, codeplugs o volcados. Consultar LICENSE, FORKING.md y LICENSES/. P121 continúa sobre la misma línea, no en una rama nueva.
