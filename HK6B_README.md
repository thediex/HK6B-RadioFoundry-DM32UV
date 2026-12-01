<!-- SPDX-License-Identifier: MIT -->
# HK6B · Documentación técnica · DM-32UV

Personalización acumulativa de [RadioFoundry](https://github.com/RadioFoundry/RadioFoundry) para Baofeng DM-32UV. Se conservan los créditos y licencias upstream: [FORKING.md](FORKING.md), [LICENSE](LICENSE).

[Inicio / English](README.md) · [Portada en español](README.es.md)

## Estado al 1 de diciembre de 2026

Base funcional: P121, commit de firmware `904bf095b1330eefce82692b9e08853d7fe29616`, rama `hk6b-v06-p119-a`. Compilado y programado en una unidad física; funcionamiento P121 confirmado por el propietario. La mejora de continuidad NXDN de P120-C se conserva en el código. No equivale a certificación ni a regresión completa.

- Interfaz NXDN, alias OAA y aumento de volumen RX histórico (caracterizado por el propietario como +6 dB).
- Historial NXDN en pantalla de llamada individual, hasta tres interlocutores (V04).
- Selección de privacidad DMR por canal y gestión de ranuras (V05).
- Región APRS UHF 433.775 MHz (P118); AFSK, no modulación LoRa. La recepción por un iGate externo no está demostrada.
- Filtro NXDN 4800 de cuatro muestras y umbral de ajuste Q112 específico del perfil (P119).
- Tolerancia LICH consecutiva de ocho tramas (P120-C); CRC, RAN y selección de llamadas no modificados por este ajuste.

![Diseño de arranque HK6B P121](docs/img/hk6b-p121-splash.svg)

*Ilustración del diseño, no fotografía del radio físico.*

## Documentación

- [Historial de versiones](docs/HK6B_VERSIONES.md)
- [Investigación y validación NXDN](docs/HK6B_NXDN_RX.md)
- [Compilación, instalación y recuperación](docs/HK6B_INSTALL_WINDOWS.md)
- [Contexto de desarrollo](HK6B_AI_CONTEXT.md)
- [Referencia histórica P115](HK6B-V05-P115.md)

Una única línea acumulativa: completar, probar, respaldar y publicar cada mejora en la rama existente. Los respaldos no son ramas de desarrollo. No publicar códecs propietarios, imágenes de fábrica, codeplugs, claves, capturas privadas ni volcados físicos.

P121 — identidad y atribución: compilación y programación verificadas; funcionamiento confirmado por el propietario. Consultar [cumplimiento y distribución](docs/HK6B_LICENCIAS.md). Además, quedan pendientes regresión integral, pruebas de falsas aperturas y finalización de llamadas, Dual Watch y medición instrumental de sensibilidad RF.

P121 añade una marca de arranque HK6B con antena y ondas en cian, adaptada al tema y a pantallas monocromas. Conserva el texto de arranque del propietario, modelo y versión; muestra la atribución a RadioFoundry cuando hay espacio. Funcionamiento confirmado; inspección detallada de About y regresión integral pendientes.
