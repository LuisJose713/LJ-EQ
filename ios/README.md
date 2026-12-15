# LJ-EQ Studio — iOS / iPadOS MVP

Implementación independiente de Windows. SwiftUI + AVAudioEngine + AVAudioUnitEQ, con 16 bandas paramétricas de frecuencia fija y ganancia ajustable en tiempo real. No reutiliza todavía el DSP C++.

## Consola táctil de Studio

La aplicación usa las 16 frecuencias fijas de la unidad de audio de iOS. La curva turquesa une las ganancias configuradas en dB sobre una escala de frecuencia logarítmica. La línea discontinua gris indica bypass. El preamp se muestra aparte. La curva de controles no representa la respuesta acústica medida ni la suma de los filtros.

- **EQ**. Toca una frecuencia para seleccionarla y arrastra verticalmente para cambiar su ganancia. Los botones − y + ajustan 0,5 dB. La flecha circular devuelve solo la banda seleccionada a 0 dB. El control de escala permite elegir entre ±24 dB y la escala automática de ±12 o ±24 dB. El botón de ampliar oculta los faders.
- **Faders**. Cada columna recibe al menos 44 puntos en los anchos habituales. Se muestran 16 columnas desde 704 puntos, ocho desde 352 y cuatro por debajo. El banco sigue a la banda seleccionada. En horizontal compacto, la gráfica y los faders aparecen lado a lado. En iPad ancho se añade un inspector con ganancia, balance y fuente.
- **Análisis**. La envolvente azul interpola 16 estimaciones de amplitud del canal izquierdo o mono. La escala derecha corresponde a esa envolvente. En Análisis puedes tocar una barra, recorrer los centros con las flechas o fijar una lectura. La pausa o el cierre de la pista descartan la lectura fijada. Una raya indica ausencia de medición. Una señal por debajo del piso de visualización se indica como ≤−90 dBFS.
- **Perfiles**. Guarda las 16 ganancias en A durante la sesión. Edita B o elige uno de los siete perfiles y pulsa Intercambiar. Esto conserva la posición, el balance, el bypass y la política de margen. La ganancia efectiva puede cambiar si el margen automático está activo. La línea ámbar discontinua muestra A y la turquesa muestra B. Se comparan los controles guardados, incluso los que no están disponibles en la pista actual.
- **Audio**. Abre un archivo y pulsa reproducir. Aquí se conservan el control de posición, pausa, parada, cierre, balance y margen automático. La carpeta superior da acceso al selector de archivos. La barra inferior distingue el preamp solicitado de la ganancia efectiva del EQ, que pasa a 0 dB en bypass.

### Validación visual pendiente en Xcode

1. Prueba en iPhone vertical y horizontal, iPad y ventana dividida. Alterna bancos, gira con la banda de 16 kHz seleccionada, amplía la gráfica y ajusta usando VoiceOver y los botones de medio decibelio.
2. Abre una pista a 22.050 Hz, comprueba que la selección se desplaza a una banda disponible y que se conservan las tres bandas inactivas. Vuelve a una fuente a 48 kHz.
3. Guarda A, cambia de perfil e intercambia dos veces. Comprueba el retorno de las ganancias, el balance y el preamp solicitado. Fija la lectura de Análisis y pausa para confirmar que vuelve a indicar ausencia de datos.
4. Verifica la pausa remota, la continuidad en segundo plano y la desconexión de auriculares. El banco de pruebas incluye una ventana sintética de 4096 muestras a 48 kHz para comprobar picos, RMS y espectro a la entrada del analizador. Es independiente de las pruebas de renderizado PCM.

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
Priorizar estabilidad y las funciones existentes: 16 bandas, perfiles, preamplificación, balance, análisis de señal, reproducción local y de fondo, controles remotos y persistencia. Posponer AUv3, EQ independiente L/R y Mid/Side. El panel de EQ usa una fila de 16 bandas cuando hay ancho suficiente y bancos de ocho o cuatro en ventanas más estrechas. El nombre del perfil se calcula según las ganancias reales. Pendiente validar visualmente iPhone e iPad en ambas orientaciones y con tamaños de texto de accesibilidad. Dos pruebas de nombre de perfil añadidas; pendientes de CI.

## Bandas disponibles por pista

El ecualizador usa la frecuencia de muestreo de la pista antes de la mezcla de salida. Solo aplica bandas con centro inferior al 45 % de esa frecuencia. Para una pista de 22.050 Hz quedan 13 bandas disponibles. Las de 10, 12,5 y 16 kHz aparecen con una raya y no reducen la ganancia automática. Sus ajustes se conservan para la siguiente pista compatible. Los controles muestran pasos de 0,5 dB. Sin pista se pueden editar todas las bandas.

La prueba PCM de regresión compara el nivel de un tono de 1 kHz a 22.050 Hz antes y después de subir 24 dB la banda de 16 kHz. El nivel debe permanecer igual dentro de una tolerancia RMS de 0,0001. Requiere el simulador de iOS o un dispositivo con XCTest.
