<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 Steven Moreno (HK6B) -->
# HK6B: identidad, atribución y distribución

HK6B es una variante independiente basada en [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry), no una distribución oficial. Mantenedor del fork: Steven Moreno (HK6B), [repositorio y soporte](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/issues). Se reconoce a los autores y mantenedores upstream y se conserva el historial Git.

## Criterios

- [LICENSE](../LICENSE) contiene los términos MIT originales. Mantener los avisos de RadioFoundry, AUTHORS, CONTRIBUTORS y los avisos SPDX/copyright de los archivos derivados. El aviso HK6B cubre únicamente las modificaciones propias, no el trabajo upstream ni de terceros.
- AUTHORS conserva los nombres originales como comentarios de atribución; la lista activa de mantenedores del fork alimenta la pantalla About. La pantalla conserva la línea MIT, el reconocimiento a RadioFoundry, el enlace de contribuyentes y los avisos de componentes.
- P121 actualiza avisos en fuentes modificadas, archivos HK6B, pruebas y copias JS correspondientes del CPS publicado. No sustituir los avisos de dependencias ni atribuir a HK6B el código generado upstream.
- Conservar [FORKING.md](../FORKING.md) y las [reglas clean-room](CLEANROOM.md); registrar procedencia de contribuciones nuevas. La revisión de cabeceras no demuestra por sí sola procedencia de todo el historial ni sustituye una auditoría legal.

## Antes de distribuir una versión

- [ ] Verificar el commit y la compilación del modelo y sus opciones; probar About en el equipo físico y comprobar que no se truncan avisos.
- [ ] Incluir LICENSE, AUTHORS, CONTRIBUTORS, FORKING.md y LICENSES/ en el paquete o documentación que acompaña a la descarga; incluir avisos y textos completos de las dependencias enlazadas según la configuración real, incluidos los de submódulos y toolchain aplicables.
- [ ] Revisar platform/hrc7000/THIRD_PARTY, core/mbe/THIRD_PARTY y licencias de fuentes Spleen, JetBrains Mono y Noto CJK si se incluyen. Verificar FreeRTOS y newlib; no asumir que la lista visible en About sustituye las licencias completas.
- [ ] Excluir imágenes stock, códec AMBE/DVSI y BIN integrado con códec salvo autorización separada; excluir claves, codeplugs, calibraciones, volcados y datos privados.
- [ ] Revisar reglas radioeléctricas aplicables y publicar resultados de validación y limitaciones sin prometer certificación.
- [ ] Verificar también artefactos y contenido web generado antes de publicar. No eliminar créditos originales ni representar HK6B como release upstream.

## Estado

La revisión del árbol de la rama anterior a P121 encontró LICENSE, AUTHORS, CONTRIBUTORS y LICENSES/, exclusión local de codecs/ y ninguna release de GitHub publicada en ese momento. No se auditó exhaustivamente cada dependencia, archivo histórico o material fuera de GitHub. P121 fue compilado y programado con CRC correcto; el propietario confirmó funcionamiento. Queda pendiente revisar individualmente los avisos en About, las dependencias y la regresión integral. No se publica ningún binario como parte de este cambio.

La pantalla de arranque P121 utiliza una marca propia HK6B; la atribución explícita permanece en About y documentación y se muestra también en arranque en pantallas altas si cabe. No se presenta como una versión oficial de RadioFoundry.
