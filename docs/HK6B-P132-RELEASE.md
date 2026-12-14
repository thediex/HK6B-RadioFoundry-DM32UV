# HK6B V12 P132 - Baofeng DM-32UV

## What's new / Novedades

- New HK6B look on the home screen, in the style of the Air Band app, in every color theme: the frequency on a
  seven-segment display (red while transmitting), a live signal meter that is always on, tiles with the channel's data
  (FM: tone, width, power, squelch; DMR: slot, color code, power; NXDN: RAN, rate, power; P25: NAC, power) and the
  calls in a card under the channel panel.
- NXDN caller ID and DMR calls keep every field they had (alias, ID, talk group, GPS position).
- Settings > Display > Classic Home brings back the previous screen. Large text, trunking, dual watch and broadcast
  FM keep their own screens.
- APRS transmits at the radio's highest power (H) by default; radios left on "As channel" move to H once.
- Default squelch 2 (was 5) for radios that never changed it; the carrier and channel-busy checks keep level 5.
- All P131 features kept.

## Validation / Validacion

- C-SKY GCC 14 build (P132-R3): FLASH 92.28 %, RAM 99.39 %; stack check: every task fits.
- Host tests: core, UI, RF, chip suites, settingsTest, aprsRadioTest, radioCoreTest: PASS.
- UI simulator layout check: 1584 screens, every theme, 0 problems.
- Field: the new home screen was checked on the author's DM-32UV.

## Firmware

File: HK6B-V12-P132.bin
Size: 831512 bytes

SHA256:
61f13df4beaf68123198ed152a206f639e4e932c09ee1df9d52c912726f8e2ce

Build: P132-R3 on P131 (P131-F01) with P131 R2.

No proprietary codec, personal codeplug or privacy keys are included.

## Installation center

https://haking-test.org/dm32uv/

Install from factory firmware or update from P121, P126, P127, P128, P129, P129 R2, P130, P130 R2 or P131.
For Update, power the radio on normally (do not hold SK1 + PTT).

Development supported by ASOREC.
