# HK6B V12 P131 - Baofeng DM-32UV

## What's new / Novedades

- Air Band app (Tools > Air Band, or the "Air Band" side key function in Settings > Keys): a receiver for the
  aeronautical band (108-136 MHz, AM) with a big seven-segment frequency, the signal, the receiver state, 8 favorites
  with a scan that stops on traffic, and live AM settings. Leaving it puts the radio back where it was.
- AM settings, saved and also used by memory channels in the air band: AM volume 1-15 (13 = factory), filter
  (Factory, Medium, Wide, Wider, Widest), gain (Auto, max fixed, -10 dB, -20 dB), an air squelch of its own, 25 / 8.33 kHz step.
- AM on the newer DM-32UV RF section (set-up B, radios shipped with DM32.NRFB.01.050). Before, the air band was received
  in FM there: quiet, muffled, and the squelch did not open (report by HJ6JCG).
- AM audio gain (FD6818 0x48) set as the factory firmware does in AM; before, the FM value stayed.
- AM squelch: level 1 opens at noise 56 (it was the chip's own threshold, 47 / 40), so a weak aircraft opens it.
- The screen shows the RF section (RF A / RF B), AM or FM!, and a report line (noise, gain cut, 0x48, 0x43) for photos.
- All P130 R2 features kept.

## Guia rapida

Tools > Banda aerea. Flechas o perilla: frecuencia. 0-9: teclear (118200 = 118.200). P1/P2: favoritos. #: guardar
favorito. SK1: monitor. SK2: barrido de favoritos. OK: ajustes. BACK: salir. Manual: https://haking-test.org/dm32uv/manual.html#es-aerea

## Validation / Validacion

- C-SKY GCC 14 build: FLASH 91.41 %, RAM 99.38 %; stack check: every task fits (UI 208 bytes free).
- Host tests: fd6818Test (with the new AM set-up test), radioCoreTest, keyassignTest, core, UI, RF and chip suites: PASS.
- UI simulator renders of the Air Band screens, English and Spanish.
- Field: AM on set-up B is new and in field testing; the rest is P130 R2, tested on DM-32UV hardware.

## Firmware

File: HK6B-V12-P131.bin
Size: 823684 bytes

SHA256:
2d4612d51306acffa928eb41e0738085d3267d0921be78c2f1b146b9aab750a1

Build: P131-F01 on P130 R2 (P130-F15).

No proprietary codec, personal codeplug or privacy keys are included.

## Installation center

https://haking-test.org/dm32uv/

Install from factory firmware or update from P121, P126, P127, P128, P129, P129 R2, P130 or P130 R2. An installed P131
is detected and not rewritten. For Update, power the radio on normally (do not hold SK1 + PTT).

Development supported by ASOREC.
