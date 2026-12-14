# LJ-EQ Studio — iOS / iPadOS MVP

Implementación independiente de Windows. SwiftUI + AVAudioEngine + AVAudioUnitEQ, con 16 bandas paramétricas de frecuencia fija y ganancia ajustable en tiempo real. No reutiliza todavía el DSP C++.

## Compilar
En macOS con Xcode y XcodeGen instalados:
```sh
cd ios
xcodegen generate
open LJEQStudio.xcodeproj
```
Seleccionar el esquema LJEQStudio, un simulador iOS 17 o posterior y ejecutar. En un dispositivo físico seleccionar el equipo de firma y, si hace falta, cambiar el identificador de paquete. El archivo de proyecto se genera desde project.yml. Las pruebas se ejecutan con Product > Test en Xcode.

## Alcance
- Importación desde Archivos/iCloud mediante selector del sistema y acceso autorizado.
- Reproducción estéreo/mono local, pausa, parada y cierre; búsqueda temporal y duración; no hay cola todavía.
- Perfil persistente, bypass, margen automático estimado, control de ganancia y presets.
- Sesión de reproducción y modo de audio de fondo; pendiente validación física.
- Desconexión de auriculares e interrupciones detienen la reproducción; no se reanuda automáticamente.
- FLAC, ALAC y WAV dependen del decodificador del sistema y deben comprobarse con muestras reales.
- No procesa TIDAL, Spotify, YouTube ni audio global. AUv3 y DSP compartido quedan pendientes; controles de pantalla bloqueada implementados, pendientes de validación.

## Puertas de validación antes de distribuir
Compilar y ejecutar tests en Xcode; escuchar cambios de cada banda y bypass con tonos y música; medir la salida PCM y picos, latencia de edición, CPU, memoria y batería. Probar Bluetooth, DAC USB-C, cambios de frecuencia, interrupciones y ruta, bloqueo de pantalla, importaciones de iCloud, archivos inválidos y grandes, y iPad en orientación horizontal/vertical. No afirmar Hi-Res, bit-perfect ni protección true peak sin medición. No hay IPA ni firma de distribución en este MVP.

## Regresión PCM
PCMRenderTests usa AVAudioEngine en modo manual offline para generar tonos estéreo y comparar RMS antes/después de cambios de las 16 bandas. Comprueba bypass, aislamiento de canales y bandas fuera de rango a baja frecuencia de muestreo. Son pruebas escritas, no resultados de ejecución. Las pruebas offline no certifican reproducción física, latencia, calidad del DAC ni rendimiento.

## Medición de señal
Panel post-EQ y antes del mezclador/salida física: picos de muestra y RMS L/R, indicación de amplitud >= 0 dBFS y 16 estimaciones espectrales Hann/Goertzel del canal izquierdo (o mono). No es FFT calibrada ni medición del DAC/true peak. Usa un buzón de 4096 muestras, bloqueo no esperante en el productor y refresco aproximado de 10 Hz en pantalla; se retira el tap al pausar, detener o salir de primer plano. El productor descarta muestras si el consumidor ocupa el buzón. Pendiente validar latencia, CPU, batería y comportamiento del tap en dispositivos reales; las pruebas nuevas no se han ejecutado.

## Edición en vivo
La regresión PCM de las 16 bandas usa ahora la misma función de edición individual que los controles de Studio, en lugar de reconfigurar todo el ecualizador. Se añade una prueba de preservación de filtros vecinos, bypass y margen. Pendiente ejecución en Xcode.

## Balance y renegociación de salida
Control de balance de salida mediante AVAudioMixerNode y grafo de salida estéreo explícito. El campo opcional del perfil v1 permite leer perfiles anteriores; el bypass desactiva la EQ, no el balance. Los medidores actuales se toman antes de este mezclador. Ante una notificación de cambio de configuración del motor activo se detiene la reproducción para evitar conservar un grafo inválido; el usuario debe volver a iniciar la pista. No es EQ independiente por canal ni aislamiento certificado. Las pruebas de migración y balance PCM están escritas, pendientes de Xcode y validación física.

## Audio persistente en segundo plano
El proyecto ya declara UIBackgroundModes=audio y activa AVAudioSession.playback únicamente al reproducir. El grafo mantiene EQ y balance durante la reproducción real al bloquear o cambiar de app; el analizador visual se suspende fuera de primer plano. Se añaden metadatos Now Playing y comandos de reproducción/pausa desde pantalla bloqueada, Centro de Control y accesorios compatibles. La pausa libera la sesión; una interrupción, desconexión de auriculares o cambio de configuración puede detener la pista. No se reproduce silencio para retener ejecución, no se inicia al arrancar iOS y no se garantiza que el sistema conserve el proceso en reposo. Los perfiles siguen persistiendo. La API no permite interceptar otras apps. Pendiente compilar y validar en dispositivo: bloqueo durante una pista, transición a segundo plano, pausa/reanudación remota, llamada, cambio de ruta y consumo energético.

## Continuidad de reproducción
La pausa, desconexión e interrupción conservan la última posición PCM observada, destruyen el grafo y permiten reanudar por orden explícita mediante un nuevo segmento. No se reanuda automáticamente por el altavoz. Si el reloj del nodo ya no está disponible, se usa el último punto observado, que puede quedar atrasado; no es garantía de continuidad exacta en segundo plano. Se rechazan pistas superiores a UInt32.max frames hasta implementar encadenamiento seguro de segmentos. La posición se conserva en memoria, no tras cierre forzado. Tres pruebas de cálculo de posición añadidas; pendiente Xcode y prueba física de interrupciones y rutas.

## Navegación temporal
Barra de progreso con búsqueda al soltar el control, tiempo transcurrido y duración. Comando remoto de posición para superficies compatibles de iOS. El arrastre no reconstruye el grafo continuamente: solo al confirmar. La reproducción pausada permanece pausada al buscar; en reproducción se conserva la sesión al reconstruir el grafo. El refresco visual a 4 Hz solo se programa con la interfaz activa y la pista reproduciéndose. No se promete transición sin cortes: falta validar latencia, controles remotos y batería. Se añaden tres pruebas de límites y conversión de posiciones; pendientes de ejecución en Xcode.

## Validación automática iOS
El script Validar-iOS.sh puede ejecutarse sin argumentos: selecciona un simulador iPhone disponible con iOS 17 o posterior; también acepta un destino explícito de simulador. Ejecuta XCTest sin firma ni distribución. El flujo ios-validation.yml solo afecta a cambios de iOS y usa macOS con Xcode; no publica IPA, no modifica Windows ni representa una prueba física. Confirmar el resultado del run para el SHA exacto antes de considerar una revisión compilada.

### Diagnóstico de CI
Las primeras dos ejecuciones se detuvieron en checkout con `fatal: couldn't find remote ref` al solicitar identificadores de 64 caracteres. Se alinea la inicialización Git con el formato SHA-256 empleado por el flujo Windows y se comprueba la revisión exacta del evento antes de compilar. Esta corrección requiere una ejecución nueva para confirmar el diagnóstico; no se han ejecutado XCTest ni la compilación de Swift en las ejecuciones fallidas. En pull_request, GITHUB_SHA corresponde al commit de integración de prueba; en push corresponde a la revisión de la rama.

## Alcance móvil ligero
Priorizar estabilidad y las funciones existentes: 16 bandas, perfiles, preamplificación, balance, análisis de señal, reproducción local y de fondo, controles remotos y persistencia. Posponer AUv3, EQ independiente L/R y Mid/Side. El panel de EQ usa una fila de 16 bandas cuando hay ancho suficiente o dos filas de ocho en espacios compactos, con desplazamiento de respaldo. El nombre del perfil se calcula según las ganancias reales. Pendiente validar visualmente iPhone e iPad en ambas orientaciones y con tamaños de texto de accesibilidad. Dos pruebas de nombre de perfil añadidas; pendientes de CI.

## Bandas disponibles por pista

El ecualizador usa la frecuencia de muestreo de la pista antes de la mezcla de salida. Solo aplica bandas con centro inferior al 45 % de esa frecuencia. Para una pista de 22.050 Hz quedan 13 bandas disponibles. Las de 10, 12,5 y 16 kHz aparecen con una raya y no reducen la ganancia automática. Sus ajustes se conservan para la siguiente pista compatible. Los controles muestran pasos de 0,5 dB. Sin pista se pueden editar todas las bandas.

La prueba PCM de regresión compara el nivel de un tono de 1 kHz a 22.050 Hz antes y después de subir 24 dB la banda de 16 kHz. El nivel debe permanecer igual dentro de una tolerancia RMS de 0,0001. Requiere el simulador de iOS o un dispositivo con XCTest.
