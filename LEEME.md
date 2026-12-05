# LJ-EQ Studio 0.4.1

Ecualizador paramétrico estéreo Java/Swing, DSP de doble precisión y empaquetado autónomo mediante JDK 21. Consulta INICIO.md para instrucciones y límites.

## Desarrollo
```
mkdir -p build input
java tools/GenerateDemo.java audio/Prueba-de-cuerdas.wav
javac --release 17 -encoding UTF-8 -d build src/lj/eq/*.java tests/lj/eq/*.java
java -Djava.awt.headless=true -cp build lj.eq.EditorTest
java -Djava.awt.headless=true -cp build lj.eq.StudioTest
java -Djava.awt.headless=true -cp build lj.eq.ProTest
java -Djava.awt.headless=true -cp build lj.eq.BandVerificationTest
java -Djava.awt.headless=true -cp build lj.eq.AudioTest audio/Prueba-de-cuerdas.wav
jar --create --file input/LJ-EQ.jar --main-class lj.eq.Main -C build lj
```

## Arquitectura y verificación
- `Equalizer` y `Biquad`: parámetros y respuesta de frecuencia; `AudioProcessor`: cascada con estado independiente por canal, transición de curvas y atenuación.
- `SignalMeter`: FFT Hann y picos de muestra; `MeterPanel`: visualizador.
- `WavPlayer`: reproducción y captura Java Sound; `Transport`: selección de rutas PCM y controles.
- `Updates`: consulta HTTPS a GitHub Releases para repo público configurado, comparación de versiones numéricas y notificación.
- `Session`: snapshot v2 con preamp; lectura de snapshots v1.

Pruebas realizadas en Linux/JDK 21: las cinco suites pasan (816 casos de ganancia PCM, error máximo 0,00001 dB frente al modelo); la captura real, drivers, DACs, latencia y reloj no pudieron medirse (sin mixers de hardware). Pendientes: backends WASAPI/Core Audio nativos, ruta de audio virtual administrada, ASIO y plug-in para VirtualDJ, compensación de deriva/relojes, procesamiento multicanal, limitador true peak, medición LUFS, dither opcional, firma/notarización y pruebas reales en Windows/macOS. No se recomienda usar esta preview en un evento sin validación previa. No se ha publicado una release de GitHub.
