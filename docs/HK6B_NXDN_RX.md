<!-- SPDX-License-Identifier: MIT -->
# HK6B — Investigación de recepción NXDN P119–P120-C

Fecha de consolidación: 2026-12-01. Pruebas de ingeniería en el DM-32UV del propietario y señales propias/autorizadas de laboratorio. Los resultados de banco resumidos aquí proceden de registros locales reportados; los registros y binarios de laboratorio se conservan fuera del repositorio. No constituyen una certificación independiente.

## Objetivo y alcance

Mejorar continuidad de voz en presencia de deterioro de señalización, sin modificar privacidad, CRC, RAN ni selección de llamadas. Separar demodulación, sincronismo y tolerancia a encabezados LICH. No confundir continuidad de voz con sensibilidad RF medida.

## Evolución del demodulador

| Fase | Resultado |
| --- | --- |
| F04 | Filtro de cuatro muestras, Q92 |
| F06 | Comparación Q72/92/112/128/144 en 45 escenarios por variante. Q112: 71,78% de voz media; Q128: 72,24%. Ambas 228/360 llamadas completas y 316/360 encontradas. En amplitud baja con ruido 300: referencia 4%, F04 32%, Q112 51%, Q128 45%. |
| F07 | Ruido gaussiano, seis niveles, 120 s por nivel y variante; 132 comprobaciones por variante, sin fallos reportados. Cero falsas llamadas o voz. |
| F08 | Seis clases de interferencia, tres semillas, 300 s por escenario, cuatro variantes. 72 escenarios, seis horas equivalentes de señal simulada. 168 comprobaciones por variante sin fallos reportados; cero falsas llamadas o voz. |
| F09 | Integración Q112 limitada al perfil NXDN 4800. Regresión host funcional 202, F07 132 y F08 168 comprobaciones: 502 sin fallos reportados. Compilación DM-32UV y prueba física: sin mejora apreciable por sí sola. |

F08: impulsos, sinusoidal, saturación, offset DC, amplitud variable y ruido mixto. Sincronismos detectados: referencia 22, F04 17, Q112 32, Q128 49. Los sincronismos no equivalen a llamadas válidas. F07/F08 negativos utilizaron el perfil NXDN 4800; no atribuir sus resultados al perfil 9600 ni a P120-C.

## Parámetros de P120-C

| Parámetro | Referencia | P120-C |
| --- | --- | --- |
| Filtro NXDN 4800 | 3 | 4 |
| Umbral Q del perfil | 92 | 112 |
| COAST_FRAMES | 2 | 8 |
| LICH_INNER_MAX | 1 | 1 |
| lost_frames | 5 | 5 |
| CRC de señalización | Activo | Activo |

El filtro y Q112 se aplican solo al perfil de 2400 símbolos/s, cuatro niveles, RRC y desviación exterior 1050 Hz. No confundir 4800 bit/s con 4800 símbolos/s. El Q_MAX genérico no cambia.

COAST_FRAMES permite continuar el procesamiento por orden de supertrama cuando el LICH no es legible y se cumplen las condiciones existentes en rx_head. No añade corrección FEC ni garantiza recuperar ocho tramas de voz; el sincronismo, CRC y otras condiciones siguen limitando el resultado. No incrementar sin pruebas negativas.

## Validación física progresiva

P120-A (4): mejora considerable reportada. P120-B (6): mejora adicional reportada. P120-C (8): funcionamiento confirmado por el propietario. No se dispone de una medida cuantitativa BER/FER, sensibilidad en dBm ni prueba ciega comparativa.

Build P120-C: FLASH 775664 B de 880 KiB; RAM 206960/211456 B; MODEM_BSS 6144/12128 B. Seis archivos del respaldo verificados mediante SHA256.

Aplicación probada: 775664 B, SHA256 75ed2a0fd21797df2fd12d27012f69a4ee1f376e6a0e8ddd09553dc9b3c1f8b3. Programación con stubtool v7: 3 sectores escritos, 187 sin cambio, CRC verificado, 8 s, salida 0.

Commit de firmware: [12ed090f](https://github.com/thediex/HK6B-RadioFoundry-DM32UV/commit/12ed090f0735747fe595fc194e9a864df3ec49ce).

## Pendientes

Repetir pruebas funcionales y negativas sobre P120-C; incluir ambos perfiles NXDN, ruido/interferencia, finalización de llamada y falsas aperturas. Medir BER/FER y sensibilidad con instrumentación calibrada si se pretende afirmar mejoras cuantitativas. Verificar DMR, FM, GPS, APRS, Dual Watch y estabilidad prolongada. Conservar P120-C como checkpoint funcional, no como garantía de regresión integral. No publicar material propietario ni comunicaciones privadas.
