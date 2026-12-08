# HK6B V10 P129 R2 - Baofeng DM-32UV

## What's new / Novedades

- Frequency Copy detects digital signals: DMR repeater and simplex (TDMA bursts), besides analog.
  Faster digital capture, confirmed on the channel raster.
- Scan step 2.5 kHz by default; keys 4 / 5 / 6 select 12.5 / 6.25 / 2.5 kHz while scanning ("STEP" on screen).
- A found signal shows a large colored ANALOG or DIGITAL label.
- CTCSS found: the tone is applied to the VFO (RX/TX), no noise; OK saves the channel with the tone.
- DMR FIND plays the identified channel: the VFO switches temporarily to DMR with its color code, slot,
  simplex and hear all ("DMR LISTENING"). BACK returns to FM; exiting restores the origin. Encrypted calls are not played.
- R2 fixes: new DMR channels from Frequency Copy / DMR FIND are saved again (the new channel's BP privacy is Global;
  it was read as an invalid map and the save was refused); the VHF sweep starts from any memory channel
  (it used to prepare on 136.000 MHz, inside the AM air band).
- All P128 features kept.

## Guia rapida

Tools > Frequency Copy: LOCAL, VHF, UHF o CUSTOM. Durante el barrido: 4 / 5 / 6 cambian el paso.
Senal encontrada: 1 ANALOG (CTCSS, el tono queda activo), 2 DIGITAL (DMR FIND con audio), OK guarda el canal.
DMR FIND: BACK vuelve a FM en la frecuencia encontrada; salir regresa al canal o VFO de origen.

## Validation / Validacion

- Physical DM-32UV testing by the owner: digital detection, selectable step, ANALOG/DIGITAL label,
  CTCSS tone and DMR FIND audio: PASS.
- R2 fixes (channel save, VHF start): C-SKY GCC 14 build and stack check PASS.
- Host simulation of the sweep engine (rasters 12.5 / 6.25 / 5 kHz, DMR simplex bursts): PASS.

## Firmware

File: HK6B-V10-P129-R2.bin
Size: 805060 bytes

SHA256:
0a7c93acd568456805b3c6c5da93c05e8fcc0209a9a9a0f4fa870e384965efa4

Build: P129-F05 on the P128 publication base (bb197ca5).

No proprietary codec, personal codeplug or privacy keys are included.

## Installation center

https://haking-test.org/dm32uv/

Install from factory firmware or update from P121, P126, P127, P128 or P129. An installed P129 R2 is detected and not rewritten.
