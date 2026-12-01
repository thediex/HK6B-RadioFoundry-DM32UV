# Copyright (c) 2026 Steven Moreno (HK6B)
# SPDX-License-Identifier: MIT
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Write-Host 'HK6B V03E - verificacion de entorno' -ForegroundColor Cyan
foreach ($tool in @('git','docker','py')) {
  $found = Get-Command $tool -ErrorAction SilentlyContinue
  if ($found) { Write-Host "[OK] $tool" } else { Write-Warning "Falta $tool" }
}
if (-not (Test-Path (Join-Path $root 'core/nxdn/nxdn_call.c'))) { throw 'No estamos dentro del arbol RadioFoundry.' }
$codec = Join-Path $root 'codecs/DM32.01.01.049.bin'
if (Test-Path -LiteralPath $codec) {
  $hash = (Get-FileHash -LiteralPath $codec -Algorithm SHA256).Hash.ToUpperInvariant()
  $expected='03107B6F600E7FA95105AF8324CFF349C0F17FE30DB249C14D11E79BAA8DA97A'
  if ($hash -ne $expected) { throw "Firmware de fabrica inesperado. SHA256: $hash" }
  Write-Host '[OK] codec de fabrica disponible LOCALMENTE, hash correcto.' -ForegroundColor Green
} else {
  Write-Warning 'Falta codecs/DM32.01.01.049.bin; no se producira imagen de voz integrada.'
}
& git -C $root status --short
