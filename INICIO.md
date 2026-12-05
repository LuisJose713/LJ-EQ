# LJ-EQ Studio 0.4.1 · inicio rápido

**Preview técnica, no homologada para eventos en vivo.**

Windows: descomprime, ejecuta `Crear-portable.cmd` (JDK 21 requerido solo al construir), abre `Portable-Windows/LJ-EQ/LJ-EQ.exe`. Copia la carpeta completa a cualquier equipo compatible; el usuario final no necesita Java.

macOS: abre Terminal en la carpeta del proyecto, ejecuta `bash Crear-Mac.command` con JDK 21 de la arquitectura correcta; abre `Portable-Mac-*/LJ-EQ.app`. El paquete debe generarse en macOS. La app aún no está notarizada; comprueba los permisos de macOS, no desactives las protecciones del sistema. La entrada de audio puede requerir autorización de micrófono y un dispositivo de audio virtual.

## Uso
- Selector de bandas abajo a la derecha: 5 a 12, incluidas 8 y 12. Cada banda tiene frecuencia, ganancia, Q/pendiente y activación. Al ampliar una curva personalizada se conservan los filtros existentes y se añaden filtros neutros; al reducir se pide confirmación y se quitan las últimas bandas; la sesión actual se guarda al cerrar.
- Audio / Pro > Preamp: atenuación de -24 a 0 dB. La gráfica EQ no incluye la atenuación; el bypass desactiva ambos. El indicador de clip señala saturación de muestras. El menú Audio / Pro permite calcular headroom conservador: suma de ganancias positivas + 1 dB de margen; requiere confirmación y no es un limitador ni garantiza ausencia de picos transitorios. No hay limitador true-peak.
- Audio / Pro > Analizador FFT: espectro de la suma mono de salida (4096 muestras), picos L/R del último bloque; no son LUFS ni true peak. El analizador puede mostrar el último bloque tras detenerse.
- Audio / Pro > Salida WAV: selecciona DAC y profundidad estricta (activada por defecto), carga WAV PCM 16/24 bits hasta 192 kHz. No convierte frecuencia internamente. El dispositivo/controlador/SO puede convertir la señal; no se certifica bit-perfect ni Hi-Res de extremo a extremo.
- Audio / Pro > Entrada en vivo: elige una entrada PCM (interfaz USB o cable virtual previamente instalado), una salida física distinta y una frecuencia/profundidad que ambos admitan. Empieza a volumen bajo; evita realimentación. El modo es experimental: no incluye corrección de deriva entre relojes ni garantía de baja latencia. Stop corta la ruta.

## TIDAL / VirtualDJ
Selecciona el dispositivo virtual como salida de la aplicación fuente. En LJ-EQ elige su extremo de captura y una salida física distinta. En VirtualDJ encamina solo el master a la ruta virtual; deja la preescucha en la salida de auriculares de tu controlador. Con una consola física, usa una entrada estéreo USB/line-in apropiada. El modo exclusivo puede eludir el dispositivo virtual. No se intercepta DRM ni se instala un controlador automáticamente. Si la ruta de audio no se abre a la profundidad seleccionada, no se reduce silenciosamente a 16 bits.

## Actualizaciones
Audio / Pro > Actualizaciones de GitHub: viene configurado `LuisJose713/LJ-EQ`; puedes cambiarlo o dejarlo vacío para desactivar. Se consulta al abrir la app y al configurar. Publica releases estables con tags `vX.Y.Z`; un commit sin release no dispara aviso. Si hay una versión superior, abre la página de releases. No descarga ni ejecuta binarios automáticamente. No se incluyen tokens; repositorios privados no están soportados en este modo.

El workflow `.github/workflows/portable.yml` construye Windows/macOS, ejecuta pruebas y permite publicar releases al subir un tag cuyo valor coincida con la versión de código. Revisa y actualiza las referencias de versión antes de cada tag nuevo. No se ha ejecutado el workflow en GitHub en esta entrega.
