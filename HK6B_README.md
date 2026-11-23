<!-- SPDX-License-Identifier: MIT -->
# HK6B · RadioFoundry · DM-32UV · V03E

Personalización basada en [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry), sobre el commit de referencia `2093f64e`. Se preservan los avisos de licencia y autoría del proyecto upstream. Revisa `FORKING.md` y `LICENSE`.

## Qué hace esta variante

- Interfaz de recepción NXDN adaptada a la pantalla real del Baofeng DM-32UV.
- Alias NXDN Over-the-Air (OAA): durante una llamada válida muestra inicialmente el ID y después el alias reconstruido, dejando el ID como dato secundario.
- Incremento de volumen del audio RX respecto de la versión de referencia; caracterizado por el propietario como +6 dB.
- Conserva la navegación y los modos del firmware, incluido Dual Watch (la visualización del alias en cada panel dual todavía necesita comprobación física específica).
- No añade descifrado de voz ni nuevas claves; la voz y la lógica de privacidad siguen perteneciendo a RadioFoundry.

**Estado de validación**: V03E se compiló y fue flasheado en una unidad DM-32UV; se comprobó en una fotografía que el alias se mostraba después del ID. No hay garantía para otras revisiones o estaciones.

## Guías esenciales

- [Contexto para asistentes y nuevas conversaciones](HK6B_AI_CONTEXT.md)
- [Compilación, instalación y recuperación](docs/HK6B_INSTALL_WINDOWS.md)
- [Registro de versiones, límites y evidencia](docs/HK6B_VERSIONES.md)
- [Reglas de desarrollo upstream](AGENTS.md)
- [Licencias y condiciones de bifurcación](FORKING.md)

## Primer uso en un PC nuevo

```powershell
# En el PC nuevo, con acceso al repositorio privado:
git clone --recurse-submodules <URL-DEL-REPOSITORIO> HK6B-RadioFoundry
cd HK6B-RadioFoundry

# De forma local, copia el archivo de fábrica lícito a codecs/ (no lo publiques).
.\scripts\HK6B_VERIFICAR.ps1
.\scripts\HK6B_COMPILAR.ps1
```

**Firmware flasheable**: la copia exacta probada se conserva por separado en el ZIP privado `HK6B-V03E-PAQUETE-PORTATIL.zip`. Ni el BIN con códec, ni la imagen original del fabricante, ni los WAV, ni los codeplugs se incluyen en GitHub.

## Línea de evolución

V01 volumen → V02/V03C interfaz → V03D banco OAA → **V03E alias OAA probado físicamente** → V04 historial y caché de alias (no implementados).
