<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 Steven Moreno (HK6B) -->

<p align="center">
  <img src="docs/img/hk6b-brand.svg" width="560" alt="HK6B Digital Radio Firmware">
</p>

# HK6B — Digital Radio Firmware

**Independent open-source firmware development for the Baofeng DM-32UV.**

[English](README.md) · [Español](README.es.md) · [Technical documentation](HK6B_README.md)

![Version](https://img.shields.io/badge/version-V06%20P121-087ea4)
![Target](https://img.shields.io/badge/target-DM--32UV-374151)
![License](https://img.shields.io/badge/license-MIT-green)

Maintained by **Steven Moreno — HK6B**, Colombia. Based on [RadioFoundry](https://github.com/radiofoundry/radiofoundry), MIT licensed. This is an independent fork, not an official upstream release.

## Project focus

HK6B develops and tests practical digital-radio improvements on the DM-32UV, with an emphasis on receive continuity, interoperability, operator usability and amateur-radio experimentation.

## HK6B developments

| Area | HK6B contribution |
|---|---|
| NXDN reception | Four-sample receive filter and profile-specific Q112 adjustment for NXDN 4800; LICH continuity tolerance increased to eight frames in P120-C. |
| NXDN display | Automatic OAA alias display and a three-caller history in the single-call interface. |
| Audio | RX audio-level improvements; historical owner-reported gain, not an independent calibrated measurement. |
| DMR | Per-channel privacy configuration and associated CPS and slot-management improvements. |
| APRS | Additional UHF region at 433.775 MHz using AFSK; not LoRa modulation. |
| Interface | Independent HK6B startup identity, maintained attribution and localized UI improvements. |
| CPS | Fork-specific codeplug editor integration and programming support. |

The underlying FM, DMR, P25, NXDN, networking and APRS architecture comes from RadioFoundry. The table identifies HK6B changes, not ownership of those protocols or the upstream implementation.

## Current checkpoint — V06 P121

<p align="center">
  <img src="docs/img/hk6b-p121-splash.svg" width="200" alt="HK6B startup design illustration">
</p>

<p align="center"><em>Conceptual startup artwork; not a photograph or a pixel-exact simulator screenshot.</em></p>

| Validation | Result |
|---|---|
| Target | Baofeng DM-32UV |
| Firmware source commit | [904bf095](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/commit/904bf095b1330eefce82692b9e08853d7fe29616) |
| Build | Successful, 1 December 2026 |
| Application image | 775,156 bytes |
| Flash / RAM | 86.02% / 97.90% |
| Programming | Stub v7, online entry, 190 sectors, CRC verified, exit 0 |
| Physical operation | Confirmed by the owner |
| Complete regression | Pending |

P120-C remains a private recovery checkpoint. P121 changes branding and attribution without changing the P120-C radio protocol logic. Other upstream radio targets remain in the source tree but are not claimed as validated HK6B targets.

## Getting started

- [Build, update and recovery guide](docs/HK6B_INSTALL_WINDOWS.md)
- [HK6B web CPS source](cps-web/)
- [Version history](docs/HK6B_VERSIONES.md)
- [NXDN research and test evidence](docs/HK6B_NXDN_RX.md)
- [Engineering context](HK6B_AI_CONTEXT.md)

The active cumulative development branch is [hk6b-v06-p119-a](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/tree/hk6b-v06-p119-a). Use the HK6B build guide rather than assuming the upstream web installer provides this fork. Preserve your own device backups before updating. No proprietary codec, private recordings, keys, stock firmware or device dumps are distributed here.

## Testing and contribution

Report HK6B-specific issues in [this repository](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/issues). Include the device model, firmware commit, reproducible steps and relevant non-sensitive logs. Contributions should preserve notices and respect the [clean-room rules](docs/CLEANROOM.md). Use authorized signals and comply with applicable radio regulations. This is experimental firmware, without warranty; full hardware regression and detailed About-screen inspection are pending.

## Credits and licensing

HK6B-specific modifications are maintained by Steven Moreno (HK6B). The original authors and contributors retain their rights and recognition. See [LICENSE](LICENSE), [AUTHORS](AUTHORS), [CONTRIBUTORS](CONTRIBUTORS), [LICENSES](LICENSES/), [FORKING](FORKING.md) and the [HK6B licensing guide](docs/HK6B_LICENCIAS.md). Third-party components retain their own licenses.

The [archived upstream presentation](README-UPSTREAM.md) and [original Chinese README](README.zh.md) preserve upstream technical context and acknowledgements. Upstream specifications, manuals and developer resources remain available under [docs](docs/README.md).

