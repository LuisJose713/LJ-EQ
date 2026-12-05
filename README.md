# LJ-EQ Studio 0.4.10 · Production Foundation

Ecualizador paramétrico de escritorio, con DSP de doble precisión, para Windows, macOS y Linux. **Versión de desarrollo; no certificada aún para eventos ni audio nativo del sistema.**

- 5–12 bandas reales, perfiles musicales y personalizados .ljeq, guardado automático local, estéreo/mono, balance, amplitud y medidores PCM/FFT/RMS/correlación.
- PCM de 16/24 bits y hasta 192 kHz según el dispositivo negociado. Las cifras de kbps describen PCM, no el bitrate original de streaming.
- Arranque limpio sin pista de muestra; la señal empieza por decisión del usuario. La muestra WAV se genera solo para las pruebas y no se empaqueta.
- Sin cuentas ni subida de audio. Actualizador de notificación HTTPS sin instalación automática.
- Construcción local con JDK 21: Windows `Crear-portable.cmd`, Mac `bash Crear-Mac.command`, Linux `bash Crear-Linux.sh`. Los scripts compilan las fuentes, ejecutan las pruebas y generan una aplicación autónoma; conserva la carpeta completa. En macOS se conserva el paquete .app completo.
- No se promete bit-perfect con DSP activo ni se certifica protección de altavoces.

Consulta [roadmap](docs/ROADMAP.md) y [criterios de producción](docs/PRODUCTION.md). Las pruebas automatizadas no sustituyen las pruebas de latencia, reconexión, estabilidad y seguridad con hardware real. WASAPI, Core Audio, ASIO, VirtualDJ, True Peak, LUFS, firma y notarización continúan pendientes.

## 0.4.10 · Equipment and system routing
- Audio → Perfiles de equipo: six adjustable starting curves, not measured calibration. Equipment profile replaces the curve and enables EQ. Export as .ljeq to retain it.
- Audio → Audio del sistema · cable virtual: explicit routing via an independently installed compatible virtual device (VB-CABLE on Windows, BlackHole on Mac), with physical output selection and advertised PCM format checks. No native system-wide capture, automatic driver installation, or OS configuration changes. Test at low volume; restore physical default output when stopping. Exclusive-mode apps and calls using separate output devices may bypass the route. Do not route the microphone through the cable.
