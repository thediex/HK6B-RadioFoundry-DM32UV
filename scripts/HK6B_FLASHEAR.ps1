# Copyright (c) 2026 Steven Moreno (HK6B)
# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][ValidatePattern('^COM[0-9]+$')][string]$Puerto,
  [Parameter(Mandatory=$true)][string]$Bin
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$loader = Join-Path $root 'tools/serial_loader.py'
$binFile=(Resolve-Path -LiteralPath $Bin -ErrorAction Stop).Path
if (-not (Test-Path -LiteralPath $loader)) { throw 'No se encuentra el cargador original.' }
if (-not (Get-Command py -ErrorAction SilentlyContinue)) { throw 'Python launcher py no disponible.' }
Write-Host 'IMPORTANTE: respaldo previo, firmware y revision DM-32UV compatibles, bateria completa.' -ForegroundColor Yellow
Get-FileHash -LiteralPath $binFile -Algorithm SHA256 | Format-List
& py -3 $loader --model dm32 --port $Puerto --dry-run $binFile
if ($LASTEXITCODE -ne 0) { throw 'La simulacion de flasheo fallo; abortando.' }
Write-Host 'Apaga el radio y enciendelo con PTT+SK1 hasta el LED verde.' -ForegroundColor Yellow
$ok=Read-Host 'Escribe INSTALAR HK6B V03E para iniciar la escritura'
if ($ok -cne 'INSTALAR HK6B V03E') { throw 'Cancelado sin escribir.' }
& py -3 -u $loader --model dm32 --port $Puerto $binFile
if ($LASTEXITCODE -ne 0) { throw 'El cargador termino con error. No desconectar durante escritura.' }
Write-Host 'Transferencia terminada; verificar encendido y recepcion.' -ForegroundColor Green
