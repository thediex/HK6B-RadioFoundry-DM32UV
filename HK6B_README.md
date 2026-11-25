<!-- SPDX-License-Identifier: MIT -->
# HK6B · RadioFoundry · DM-32UV · P117 acumulativo

Personalización acumulativa basada en [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry), con evolución de V01 a V04 y P111/P113/P115/P116/P117. Se preservan los avisos de licencia y autoría del proyecto upstream. Revisa `FORKING.md` y `LICENSE`.

## Qué incorpora esta variante

- Ajustes de audio y evolución de la interfaz RX.
- NXDN: recepción de alias Over-the-Air (OAA), presentación inicial del ID y posterior alias, manteniendo el ID como referencia.
- Historial NXDN independiente de hasta tres interlocutores, con alias/ID, destino y antigüedad; evita duplicar una llamada continua.
- Motorola Basic Privacy: selector global/desactivado/ranuras 1–4, asociación de ranura por canal y edición/persistencia de claves en el radio.
- CPS independiente: consulta y modificación de cuatro claves BP mediante Web Serial, con confirmación y relectura.
- Conserva las demás funciones heredadas del firmware RadioFoundry.

**Estado de validación**: el propietario confirma que las funciones acumuladas hasta P117 funcionan en su Baofeng DM-32UV y han sido comprobadas físicamente. Esta evidencia corresponde al equipo del propietario.

## Guías esenciales

- [Contexto de ingeniería acumulativo](HK6B_AI_CONTEXT.md)
- [Compilación, instalación y recuperación](docs/dm32/HK6B_INSTALL_WINDOWS.md)
- [Registro de versiones y evidencia](docs/dm32/HK6B_VERSIONES.md)
- [Auditoría de diferencias V04→P117](docs/dm32/HK6B_AUDITORIA_V04_P117.md)
- [Reglas de desarrollo upstream](AGENTS.md)
- [Licencias y condiciones de bifurcación](FORKING.md)

## Preservación

Los binarios con códec, firmware original, codeplugs personales, claves, WAV, respaldos y datos reales se conservan fuera del repositorio. No publicar información privada del equipo.

## Línea de evolución

V01 audio → V02/V03C interfaz → V03D/V03E NXDN OAA y alias → V04 historial de tres interlocutores → P111/P113 privacidad BP → P115 asociación por canal y ranuras → P116 edición desde radio → **P117 CPS Web Serial y panel independiente**.
