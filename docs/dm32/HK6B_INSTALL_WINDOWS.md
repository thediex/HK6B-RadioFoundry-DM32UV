<!-- SPDX-License-Identifier: MIT -->
# Instalación / compilación HK6B acumulativo P117 en Windows 10/11

## Requisitos

- Git for Windows y GitHub CLI autenticada para clonar el repositorio privado.
- Docker Desktop con motor Linux para compilar.
- Python 3 y `pyserial` para conectar el programador serial del DM-32UV.
- El archivo original de fábrica compatible con tu radio `DM32.01.01.049.bin` **solo de uso local**; confirma legitimidad y SHA256 de fuente.
- Un Baofeng DM-32UV con revisión y cargador compatibles, batería cargada, cable estable, respaldo del codeplug y un método probado de recuperación.

## Clonar y compilar

```powershell
git clone --recurse-submodules <URL-DEL-REPO-PRIVADO> HK6B-RadioFoundry
cd HK6B-RadioFoundry

# Copia legítima de firmware de fábrica, SOLO LOCAL:
# Copy-Item C:\RUTA-SEGURA\DM32.01.01.049.bin .\codecs\

.\scripts\HK6B_VERIFICAR.ps1
.\scripts\HK6B_COMPILAR.ps1
```

La suma SHA256 conocida para `codecs/DM32.01.01.049.bin` es
`03107B6F600E7FA95105AF8324CFF349C0F17FE30DB249C14D11E79BAA8DA97A`.

`HK6B_COMPILAR.ps1` requiere que esté presente y comprueba el hash; genera un artefacto bajo `build/dm32/` sin modificar los paquetes/binarios de recuperación conservados por separado. La rama P117 es acumulativa e incluye NXDN/OAA, historial NXDN y Motorola Basic Privacy. En la compilación original se utilizó `ghcr.io/radiofoundry/rfoundry-csky-gcc14:20261011b`, `BOARD=dm32`, `CONFIG_LANG_DEFAULT_ES=y`, `RFOUNDRY_PRESET=full`.

## Flasheo

**Preferencia:** para reproducir el estado actual, utilizar el BIN P117 exacto que el operador ya probó y conserva en su paquete personal, verificando su SHA256 contra el manifiesto local. No reconstruir ni sustituir ese BIN con una compilación nueva sin validarla primero. Conservar V03E y V04 como puntos históricos de recuperación independientes.

Con el radio apagado, mantén **PTT + SK1** y enciende hasta el LED verde. Luego:

```powershell
py -3 -m pip install pyserial
.\scripts\HK6B_FLASHEAR.ps1 -Puerto COM7 -Bin "C:\HK6B-V03E\01_FIRMWARE\RadioFoundry-HK6B-V03E.bin"
```

El script primero ejecuta una simulación `--dry-run` y exige escribir una frase de confirmación antes de enviar el BIN. El puerto COM puede cambiar entre PC. Nunca compartas el archivo con códec ni la programación de un equipo concreto en GitHub.

## Recuperación

1. Comprueba el modelo y la revisión, el estado del cable, Python y COM.
2. Si el radio aún entra en cargador, usa PTT+SK1 y un BIN original **verificado y autorizado** del modelo. No borres ni restaures calibraciones de otro equipo.
3. Conserva por separado tu copia del codeplug y del firmware original. El ZIP privado de respaldo no es un respaldo de calibración.
4. Si no entra en el cargador, consulta el procedimiento oficial específico de tu revisión en lugar de experimentar con imágenes de otros modelos.

## Verificación de resultado

Confirma encendido, menú, volumen, recepción/transmisión autorizada, Dual Watch y aparición de alias solo cuando lo transmite una estación de prueba autorizada. No confundir alias aprendidos por DSDPlus con recepción directa OAA del firmware. El operador confirmó físicamente la recepción OAA y las funciones acumuladas posteriores hasta P117 en su DM-32UV.
