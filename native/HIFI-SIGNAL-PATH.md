# Fidelidad de la ruta de señal

## Ruta actual de Windows

- Salida automática: APO de sistema compartido. El monitor WASAPI es de lectura; no recircula el audio. El motor externo depende de la configuración del reproductor y de Windows. No garantiza la frecuencia original del archivo.
- VB-CABLE: dos relojes independientes, SRC adaptativo y mezcla compartida; no bit-perfect. No se desactiva el SRC en esa ruta porque produciría desbordamientos o cortes con relojes no sincronizados.
- DSP: coeficientes, estados y cálculo de filtros en double; transporte Float32. Los enteros de 24 bits pueden representarse exactamente al convertirlos a Float32 normalizado; los enteros de 32 bits pueden redondearse.
- Limitador de seguridad de cable: activado por defecto, explícitamente desactivable antes de iniciar. Sin limitador, ajustar preamplificación y vigilar clipping; el motor todavía satura muestras fuera de escala. Los filtros dinámicos configurados siguen activos.
- TPDF opcional solo en la última cuantización local a PCM entero de 16/24 bits; desactivado por defecto. No se aplica a float, 32 bits enteros, underruns o bloques fallidos. Windows podría realizar una conversión adicional. No confundir con preservación bit-perfect.
- Bypass de EQ no es bypass de toda la cadena. Balance, dinámica, limitadores, SRC y mezcla pueden seguir modificando la señal.

## FLAC y MQA

FLAC se decodifica en el reproductor; LJ-EQ recibe PCM, no el archivo comprimido. MQA codificado requiere preservar su señalización para decodificación por un DAC. No se implementa un decodificador, reinsertador de señalización ni certificación MQA; procesar PCM decodificado no asegura que el DAC reconozca MQA. Para passthrough MQA, usar una ruta directa compatible del reproductor al DAC sin DSP ni cable virtual.

## Próximos requisitos para una ruta realmente transparente

Una ruta de fuente PCM controlada por la aplicación y render exclusivo WASAPI debe negociar formato exacto (IsFormatSupported), no convertir silenciosamente, y distinguir paso directo de ecualización. El bypass bit-perfect necesita copia de bytes sin DSP, ganancia ni dither y reloj único. La captura de la mezcla compartida no puede recuperar resolución ni frecuencia perdidas. No presentar estas funciones como existentes hasta probarlas. Compatibilidad MQA avanzada requiere integración autorizada con el decodificador/renderer. Validar DAC real, tasa negociada, null test de bytes, THD+N, IMD, ruido y estabilidad a 44.1/48/88.2/96/176.4/192 kHz.
