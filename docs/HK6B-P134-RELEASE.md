# HK6B V13 P134 - Baofeng DM-32UV

## What's new / Novedades

- The radio names its HK6B version (issue #3): "HK6B V13 P134" at the bottom of the boot screen, in
  Settings > My radio > About (Firmware line) and in the debug link VERSION reply (hk6b=), which the web installer
  shows. Until P133 the radio only showed the source commit: P132 and P133 showed "ecffd91-dirty", the P131 commit,
  so a radio already on P133 looked like P131. The Build line in About is still the commit.
  / El radio dice su version HK6B: "HK6B V13 P134" al encender, en Ajustes > Mi radio > Acerca de (Firmware) y en el
  instalador web. Hasta P133 solo mostraba el commit ("ecffd91-dirty"), que parecia P131.
- Built from this tagged commit (a5bc5421), with no uncommitted changes: the build ID the radio shows matches GitHub
  and no longer ends in "-dirty". / Compilado desde este commit etiquetado: el codigo que muestra el radio coincide
  con GitHub y ya no dice "-dirty".
- 0 + knob = zone (issue #2): Settings > Keys > 0 + knob = zone: On. On the home screen, on a channel, hold 0 and
  turn the channel knob to change zone; the knob alone still changes channel. With it on, holding 0 no longer opens
  the FM radio (still in Tools). Off by default. / Ajustes > Teclas > 0 + perilla = zona: Si. Mantener oprimido el 0
  y girar la perilla cambia de zona; la perilla sola sigue cambiando de canal.
- All P133 features kept.

## Guia rapida

Ajustes > Teclas > 0 + perilla = zona: Si. Ver la version: Ajustes > Mi radio > Acerca de.
Manual: https://haking-test.org/dm32uv/manual.html#es-zonas

## Validation / Validacion

- C-SKY GCC 14 build from commit a5bc5421, clean tree: FLASH 92.63 %, RAM 99.40 %; stack check: every task fits.
- Host tests: input, keyassign, settings, uiFlow, debuglink and radio core suites: PASS. UI simulator: About,
  0 + knob and the knob alone checked.
- Field: runs on the author's DM-32UV; the version name and 0 + knob = zone checked on the radio.

## Firmware

File: HK6B-V13-P134.bin
Size: 834668 bytes

SHA256:
ca10efda031c1f3d82e3ff61b9fbb18e0cdc550a2d0fc0255105d7a0fdf9903f

Build: commit a5bc5421 (tag HK6B-V13-P134), clean.

No proprietary codec, personal codeplug or privacy keys are included.

## Installation center

https://haking-test.org/dm32uv/

Install from factory firmware or update from P121, P126, P127, P128, P129, P129 R2, P130, P130 R2, P131, P132 or P133.
An installed P134 is detected and not rewritten. For Update, power the radio on normally (do not hold SK1 + PTT).

Development supported by ASOREC.
