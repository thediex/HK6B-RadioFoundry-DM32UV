<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 Steven Moreno (HK6B) -->

<p align="center"><img src="docs/img/hk6b-brand.svg" width="560" alt="HK6B Digital Radio Firmware"></p>

# HK6B — Firmware de radio digital

**Desarrollo independiente de código abierto para el Baofeng DM-32UV.**

[English](README.md) · [Español](README.es.md) · [Documentación técnica](HK6B_README.md)

![Version](https://img.shields.io/badge/version-V06%20P121-087ea4) ![Target](https://img.shields.io/badge/radio-DM--32UV-374151) ![License](https://img.shields.io/badge/licencia-MIT-green)

Desarrollos HK6B mantenidos por **Steven Moreno — HK6B**, Colombia. Basado en [RadioFoundry](https://github.com/radiofoundry/radiofoundry), bajo licencia MIT. Variante independiente, no distribución oficial del proyecto original.

## Objetivo

Mejorar la continuidad de recepción digital, interoperabilidad, experiencia del operador y experimentación en radioafición sobre el DM-32UV.

## Aportes HK6B

| Área | Desarrollo |
|---|---|
| Recepción NXDN | Filtro de cuatro muestras y Q112 específico de NXDN 4800; tolerancia de continuidad LICH de ocho tramas en P120-C. |
| Interfaz NXDN | Alias OAA automático e historial de tres interlocutores en llamada individual. |
| Audio | Mejoras de nivel RX; ganancia histórica reportada por el propietario, sin medición independiente calibrada. |
| DMR | Privacidad configurable por canal, gestión de ranuras y ajustes CPS asociados. |
| APRS | Región adicional UHF 433,775 MHz mediante AFSK, no LoRa. |
| Identidad | Marca de arranque HK6B, atribución y personalización de interfaz. |
| CPS | Integración del editor de codeplug y programación específicos del fork. |

La arquitectura base FM, DMR, P25, NXDN, APRS y redes procede de RadioFoundry; los aportes anteriores no implican autoría sobre esa arquitectura ni los protocolos originales.

## Versión actual — V06 P121

<p align="center"><img src="docs/img/hk6b-p121-splash.svg" width="200" alt="Ilustración del inicio HK6B"></p>

*Ilustración conceptual; no fotografía ni captura exacta del simulador.*

| Validación | Resultado |
|---|---|
| Equipo | Baofeng DM-32UV |
| Código de firmware | [904bf095](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/commit/904bf095b1330eefce82692b9e08853d7fe29616) |
| Compilación | Correcta, 1 de diciembre de 2026 |
| Aplicación | 775.156 bytes |
| FLASH / RAM | 86,02 % / 97,90 % |
| Programación | Stub v7 con radio encendido, 190 sectores, CRC correcto, salida 0 |
| Operación física | Confirmada por el propietario |
| Regresión integral | Pendiente |

P120-C permanece como respaldo privado de recuperación. P121 modifica identidad y atribución sin alterar la lógica de protocolos de P120-C. Los demás modelos upstream se conservan en el árbol de código, pero no se presentan como objetivos HK6B validados.

## Instalación y documentación

- [Compilación, actualización y recuperación](docs/HK6B_INSTALL_WINDOWS.md)
- [Código del CPS web HK6B](cps-web/)
- [Historial de versiones](docs/HK6B_VERSIONES.md)
- [Investigación y pruebas NXDN](docs/HK6B_NXDN_RX.md)
- [Contexto de ingeniería](HK6B_AI_CONTEXT.md)

Rama acumulativa [hk6b-v06-p119-a](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/tree/hk6b-v06-p119-a). Utilizar la guía HK6B, sin asumir que el instalador web upstream instala este fork. Mantener respaldos propios. No se distribuyen códecs propietarios, capturas privadas, claves, firmware de fábrica ni volcados de equipos.

## Soporte y contribuciones

Reportar problemas específicos en [Issues de HK6B](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/issues), indicando modelo, commit, pasos de reproducción y registros no sensibles. Respetar las [reglas clean-room](docs/CLEANROOM.md), las licencias y la normativa radioeléctrica. Firmware experimental sin garantía; regresión integral y revisión detallada de About pendientes.

## Créditos y licencias

Los aportes propios HK6B son mantenidos por Steven Moreno (HK6B). Se conservan los derechos y créditos de los autores originales y las licencias de terceros: [LICENSE](LICENSE), [AUTHORS](AUTHORS), [CONTRIBUTORS](CONTRIBUTORS), [LICENSES](LICENSES/), [FORKING](FORKING.md) y [guía de licenciamiento HK6B](docs/HK6B_LICENCIAS.md).

La [presentación original archivada](README-UPSTREAM.md), el [README original en chino](README.zh.md) y la [documentación upstream](docs/README.md) permanecen disponibles como referencia técnica e histórica.

