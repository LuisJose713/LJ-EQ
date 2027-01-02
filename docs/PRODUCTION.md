# Criterios de producción LJ-EQ

Esta versión elimina el arranque de muestra y exige pruebas locales antes de generar paquetes. La rama main continúa como desarrollo hasta cumplir las puertas de salida.

## Puertas para 1.0

- Compilación limpia y pruebas de regresión en Windows x64, macOS Intel/ARM64 y Linux; artefactos firmados y hashes de descarga; instalación nativa autónoma en equipos limpios.
- Captura/render nativos con negociación de formato, selección de salida, prevención de realimentación, detección de desconexión y recuperación manual segura. No iniciar captura al arrancar ni restaurarla automáticamente.
- Medir latencia extremo a extremo y pérdidas de audio con DAC/consola físicos. Realizar una prueba prolongada de al menos 8 horas en cada plataforma objetivo, incluyendo cambios de configuración y desconexiones.
- Validar rutas master/cue independientes en VirtualDJ; no tratar WASAPI loopback como reemplazo de una ruta ASIO validada.
- Verificar limitador y medidor true peak con referencia independiente, LUFS y filtros; verificar que la salida respete límites de equipos físicos mediante protección externa adecuada.
- Revisar dependencias, permisos, manejo de configuraciones no confiables y actualizaciones; firmar/notarizar instaladores. Sin login ni telemetría de audio.
- Probar recuperación de perfiles, cancelación, cierre, archivos dañados y controles con teclado/ratón en pantallas HiDPI y equipos reales.

## Uso en eventos

Probar previamente a bajo volumen la cadena completa y mantener un camino alternativo físico de reproducción. No usar una versión de desarrollo como único procesador de un evento. El DSP no reemplaza el limitador de potencia del amplificador o del sistema de altavoces.
