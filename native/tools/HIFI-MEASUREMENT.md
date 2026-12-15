# Medición digital Hi-Fi (laboratorio)
Herramienta offline, Python 3, sin dependencias externas. No abre dispositivos ni cambia la configuración de audio.

```bash
python native/tools/measure_pcm.py null original.wav salida.wav
python native/tools/measure_pcm.py tone salida.wav --frequency 1000
cd native/tools
python -m unittest -v test_measure_pcm
```

Usar fragmentos RIFF/WAVE PCM entero clásico (tag 1) mono/estéreo de hasta 10 s, 16/24/32 bits, 44.1–192 kHz. Se rechaza WAVEFORMATEXTENSIBLE para no confundir contenedor y bits válidos. Null test requiere formato y longitud iguales y alineación exacta externa; compara bytes de datos, no metadatos. El campo format contiene Hz, canales y bytes por muestra. Un valor JSON null en una relación logarítmica significa que no hay potencia suficiente o que el cociente no está definido (residual cero en el caso de identidad exacta). La salida incluye pico de error, número de muestras distintas y residual por canal.

Para THD+N usar tono coherente, p.ej. 1 kHz con 1 s de señal estable, descartando transitorios antes de medir. Se sustraen DC y fundamental ajustada por proyección seno/coseno. El residual de banda digital completa incluye ruido, armónicos y otras componentes; no es SNR aislada, THD independiente, ni medición AES17 limitada en banda. Pruebas de referencia sintética validan 18 combinaciones de tasa y profundidad en estéreo y una armónica a -60 dB. No son resultados del motor LJ-EQ.

Para probar bypass real: obtener PCM original y captura digital independiente del endpoint, sin conversión ni alineación automática; comprobar identidad de bytes. Una captura loopback compartida no certifica la salida exclusiva del DAC. Para DAC analógico se requiere instrumental calibrado y metodología de medida. MQA requiere una ruta y decodificador compatibles; esta herramienta no autentica MQA ni valida su señalización.
