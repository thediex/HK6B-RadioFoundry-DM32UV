# Copyright (c) 2026 Steven Moreno (HK6B)
# SPDX-License-Identifier: MIT
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'HK6B_VERIFICAR.ps1')
$codec = Join-Path $root 'codecs/DM32.01.01.049.bin'
if (-not (Test-Path -LiteralPath $codec)) { throw 'Falta el firmware de fabrica autorizado en codecs/. No producir BIN incompleto.' }
if (-not (Get-Command docker -ErrorAction SilentlyContinue)) { throw 'Docker Desktop no encontrado.' }
Push-Location $root
try {
  $volume = "${root}:/work"
  & docker run --rm -v $volume -w /work ghcr.io/radiofoundry/rfoundry-csky-gcc14:20261011b make -j4 BOARD=dm32 CONFIG_LANG_DEFAULT_ES=y RFOUNDRY_PRESET=full
  if ($LASTEXITCODE -ne 0) { throw 'Fallo de compilacion; no flashear.' }
} finally { Pop-Location }
$out = Join-Path $root 'build/dm32/rfoundry_dm32_codec.bin'
if (-not (Test-Path -LiteralPath $out)) { throw 'No se produjo rfoundry_dm32_codec.bin.' }
Write-Host "[OK] Imagen con codec: $out" -ForegroundColor Green
Get-FileHash -LiteralPath $out -Algorithm SHA256 | Format-List
Write-Warning 'Un BIN recompilado no es necesariamente byte a byte el V03E validado. Probar antes de distribuir.'
