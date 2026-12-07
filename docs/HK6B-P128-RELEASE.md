# HK6B V09 P128 - Smart Signal Identification

Fecha: 2026-12-07
Autor de las modificaciones: Steven Moreno - HK6B
Proyecto base: RadioFoundry
Equipo: Baofeng DM-32UV
Base: HK6B V08 P127 (commit 83b7e59a)

## Novedades / What's new

- DMR FIND: identificacion DMR en recepcion de una frecuencia digitada o encontrada.
  Color code, slot (repetidoras), talkgroup o ID de llamada privada, marca ENC
  (indicador de privacidad en la cabecera LC) y estimacion RAS (NO / LIKELY).
- Escucha continua hasta BACK; el TG/ID se actualiza con cada llamada.
- TG/ID desde cabecera, LC embebido (entrada tardia) y terminador; sin filtro FID
  (sistemas Motorola FID 0x10).
- OK guarda la frecuencia como canal DMR (CC, slot y contacto; crea "TG nnnn" si no existe).
- Frequency Copy: tecla 1 ANALOG identifica CTCSS, tecla 2 DIGITAL abre DMR FIND.
- Barrido VHF se detiene en la primera senal (igual que UHF y CUSTOM).
- Pantalla DMR FIND con barra de estado de color y recuadros grandes.
- Solo recepcion: no transmite automaticamente ni guarda sin confirmacion.

## Firmware

Archivo: HK6B-V09-P128.bin
Origen: P128-F05E-59.
Tamano: 802236 bytes.
SHA256: 683E603E088885FDC2AAB274C56853316AE3790F2C9D66230CC0B232667DC5B2

FLASH: 89.03%.
RAM: 208376 de 211456 bytes. RAM disponible: 3080 bytes.
Stack check: PASS (radio_task 484 bytes libres).

## Validacion

- Pruebas fisicas DMR FIND aprobadas por HK6B: simplex de laboratorio y repetidora BS
  (CC 7, TG 15000 confirmado con DSD), escucha continua, guardado de canal.
- Compilacion GCC14 C-SKY: PASS.
- Regresion host y regresion integral de otros modos: pendientes.
- Instalacion/actualizacion web P127 a P128: pendiente de prueba fisica.

## Limitaciones

- RAS es una estimacion heuristica, no una confirmacion.
- TS solo con sync de repetidora (BS) o TDMA directo.
- Al guardar, TX = RX; en repetidoras ajustar TX.

## Publicacion

No incluye codecs propietarios, codeplugs personales ni claves.
Centro de instalacion: https://haking-test.org/dm32uv/
