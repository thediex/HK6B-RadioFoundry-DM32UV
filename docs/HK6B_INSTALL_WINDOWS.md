<!-- SPDX-License-Identifier: MIT -->
# Compilación, instalación y recuperación HK6B V06 P121

## Requisitos

Git for Windows, Docker Desktop con motor Linux, Python 3 y pyserial, DM-32UV compatible y cable estable, batería suficiente y respaldos propios. El archivo original autorizado DM32.01.01.049.bin se mantiene exclusivamente en codecs/ de forma local. Verificar procedencia y compatibilidad. No publicar el códec ni imágenes de fabricante.

## Compilación

Desde la raíz de la copia de trabajo existente, rama hk6b-v06-p119-a:

```powershell
docker run --rm --pull never --network none --mount "type=bind,source=$($PWD.Path),target=/src" -w /src ghcr.io/radiofoundry/rfoundry-csky-gcc14:20261011b make BOARD=dm32
```

La imagen debe estar disponible localmente. Revisar configuración, dependencias y salida de make; ejecutar make BOARD=dm32 size en el mismo entorno. P120-C registró FLASH 775664 B (86,08%), RAM 206960/211456 B (97,87%) y MODEM_BSS 6144/12128 B (50,66%). Conservar BIN, ELF, MAP y manifiesto SHA256 privados. Una recompilación puede tener hash distinto por metadatos; no es idéntica al BIN probado.

## Actualizar una instalación compatible existente

La prueba P120-C utilizó stubtool v7, puerto COM3 y --write-app, que escribe la aplicación y verifica CRC; no es un procedimiento universal de primera instalación. Verificar el puerto y la revisión del radio, cerrar aplicaciones seriales y conservar respaldos de programa y datos del propio equipo. El BIN de aplicación probado tiene SHA256 75ed2a0fd21797df2fd12d27012f69a4ee1f376e6a0e8ddd09553dc9b3c1f8b3.

```powershell
$firmware = Join-Path $PWD "RESPALDO-P120-C/HK6B-V06-P120-C.bin"
if ((Get-FileHash $firmware -Algorithm SHA256).Hash -ne "75ED2A0FD21797DF2FD12D27012F69A4EE1F376E6A0E8DDD09553DC9B3C1F8B3") { throw "SHA256 incorrecto" }
python -u .\stub\stubtool.py COM3 --board dm32 --slow-cable --wait 60 --baud off --write-app "$firmware" --boot reset
```

Radio apagado antes de iniciar; encender cuando la herramienta solicite conexión ROM. Confirmar salida 0, CRC y reinicio. No usar --force. No confundir BIN de aplicación con BIN integrado con códec. Para primera instalación o recuperación consultar documentación upstream de la revisión concreta.

## Recuperación y pruebas

Mantener respaldos privados de programa, datos, codeplug y calibración del mismo equipo. No restaurar calibración de otro radio. Si falla una actualización, conservar logs y usar el último BIN compatible verificado mediante el método probado; si no entra en ROM, consultar procedimiento específico. No interrumpir equipos en servicio.

Probar arranque, audio, llamadas propias, fin de llamada, falsas aperturas, FM, DMR, NXDN, GPS, APRS y Dual Watch. No confundir compilación con validación física integral.

## Git

Usar Git for Windows para publicar si WSL no tiene conectividad HTTPS. Verificar HEAD y ls-remote. No abrir otra rama para cada mejora; mantener checkpoints privados. Las actualizaciones documentales no requieren reprogramar el radio.

## Identidad y distribución P121

P121 fue compilado y programado correctamente; el propietario confirmó funcionamiento. El BIN P120-C anterior permanece como recuperación. Antes de distribuir un paquete, aplicar [la lista de comprobación de licencias](HK6B_LICENCIAS.md). No distribuir un BIN combinado con el códec propietario sin autorización independiente.

## Actualización P121 desde firmware operativo

Método probado el 1 de diciembre de 2026, con CONFIG_STUB_ENTRY habilitado. Cerrar aplicaciones seriales y detener servicios del radio antes de actualizar. Mantener el radio encendido y usar el puerto confirmado (COM3 en la prueba).

```powershell
$firmware = Join-Path $PWD 'RESPALDO-P121/HK6B-V06-P121.bin'
if ((Get-FileHash $firmware -Algorithm SHA256).Hash -ne '67813ECA7D7F4CAA0B37D2446B86A44AC8D1328F4A83B6A598A3C7DE086FC703') { throw 'SHA256 incorrecto' }
python -u .\stub\stubtool.py COM3 --board dm32 --rfoundry-enter --baud off --write-app "$firmware" --boot reset
```

Resultado observado: stub v7, 190 sectores, CRC correcto, 77 s, reset enviado, salida 0. No usar --force; no desconectar durante escritura. P121 consume FLASH 775152 B y RAM 207008 B; la regresión completa queda pendiente.
