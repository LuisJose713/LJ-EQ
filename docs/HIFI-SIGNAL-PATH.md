# Fidelidad de la ruta de señal

## Ruta VB-CABLE actual

- Es una ruta de mezcla compartida con SRC adaptativo entre los relojes de captura y render. No es bit-perfect y no garantiza conservar la frecuencia original del archivo.
- El limitador de seguridad está activado por defecto a -1 dBFS. Puede desactivarse explícitamente al iniciar la ruta; si se desactiva, el usuario debe ajustar el preamplificador y vigilar el clipping.
- El dither TPDF es opcional y está desactivado por defecto. Solo se admite en la cuantización final a PCM entero de 16 o 24 bits. No se aplica a float, PCM entero de 32 bits, muestras no finitas ni frames que no hayan sido procesados por el motor.
- El dither no restaura información perdida, no elimina el SRC y no convierte la ruta en bit-perfect. Windows o el dispositivo pueden realizar conversiones adicionales.
- El bypass del ecualizador no equivale a bypass de toda la cadena: balance, dinámica, limitador, SRC y mezcla pueden seguir alterando la señal.

## FLAC y MQA

FLAC se decodifica en el reproductor; LJ-EQ recibe PCM, no el archivo comprimido. No se implementa decodificador MQA ni passthrough de señalización MQA. Para una ruta MQA directa, usar una salida compatible del reproductor al DAC sin DSP ni cable virtual.

## Validación pendiente

Las pruebas sintéticas del conversor no demuestran reproducción bit-perfect en Windows ni en un DAC. Antes de afirmar transparencia deben verificarse formato negociado, reloj único, copia exacta de bytes en bypass, tasas de muestreo habituales y estabilidad en hardware real.
