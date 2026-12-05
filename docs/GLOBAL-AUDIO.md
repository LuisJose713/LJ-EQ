# Audio global — conexión actual y objetivos de producción

La aplicación procesa PCM en vivo con su DSP y los controles se aplican durante la reproducción. Requiere una ruta virtual independiente instalada por el usuario. No se captura ni se graba el micrófono como parte del modo global.

Windows: instala VB-CABLE desde https://vb-audio.com/Cable/ y configura CABLE Input como salida de las aplicaciones o del sistema. Abre Audio global y elige CABLE Output como entrada, y unos altavoces o DAC físicos como salida. Mac: BlackHole 2ch desde https://existential.audio/blackhole/ y la misma separación de entrada/salida. No actives la escucha directa del cable. Baja el volumen, comprueba las rutas y comienza con Bypass. Se ofrecen los formatos PCM comunes que anuncian ambos dispositivos, sujetos a verificación al abrir. El sistema puede convertir la señal antes de entregarla.

Para probar: con una canción reproduciéndose, modifica una banda de 4 kHz o 8 kHz a -6 dB, confirma que el analizador recibe señal y compara con Bypass. Para detener, restaura la salida física del sistema. Una llamada puede usar una salida de comunicaciones diferente y TIDAL en modo exclusivo puede evitar la ruta. No se garantiza un formato físico del DAC ni latencia real. 

Objetivo de producción: integración de efectos de salida APO en Windows (https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/audio-processing-object-architecture), o dispositivo virtual nativo firmado; ruta Core Audio en macOS. WASAPI loopback solo captura y no reemplaza la reproducción original. Se requiere probar controladores y restauración en equipos reales. No instalar controladores sin autorización, debilitar protecciones del sistema ni declarar integración nativa antes de validarla.
