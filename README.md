# LJ-EQ Studio 0.4.1 · Professional audio preview

Ecualizador paramétrico de escritorio para uso doméstico Hi-Fi, Windows y macOS. Código Java/Swing y DSP de doble precisión. **Preview técnica; todavía no release estable.**

- 5–12 bandas configurables con filtros reales. Cambiar una curva personalizada de 8 a 12 conserva los filtros y añade cuatro neutros.
- PCM 16/24 bits, 44.1–192 kHz; 816 casos de ganancia PCM verificados localmente, error máximo medido 0.00001 dB frente a la respuesta teórica; aislamiento L/R y bypass neutro. Cinco suites locales aprobadas en Linux/JDK 21.
- FFT, medidores de pico de muestra, preamp y recomendación de margen conservador; no limitador true-peak.
- Selección de dispositivo PCM, WAV y entrada en vivo experimental. Captura nativa WASAPI/Core Audio/ASIO, VirtualDJ master/cue, deriva de reloj, mediciones con consolas/DAC y latencia pendientes. No certificación bit-perfect con EQ activa.
- Actualizaciones: consulta de releases públicas de este repositorio. No instala automáticamente ejecutables. No hay release estable publicada todavía.
- Paquetes autónomos por plataforma con Java integrado; `jpackage` necesita JDK 21 solo durante la compilación. Firma y notarización pendientes.

Consulta [inicio](INICIO.md), [desarrollo](LEEME.md) y [roadmap](docs/ROADMAP.md). La demo se genera con `java tools/GenerateDemo.java audio/Prueba-de-cuerdas.wav`; no se distribuyen canciones comerciales. El workflow de release requiere un tag `v0.4.1` y ejecuta las pruebas antes de empaquetar.

## 0.4.1 — Signal & Profiles

12 perfiles (incluidos géneros), diagnóstico PCM de entrada/salida y duración de buffers, actualización HTTPS con tamaño máximo y sin redirecciones. No mide el bitrate comprimido de TIDAL ni la latencia física. Las rutas nativas están pendientes.
