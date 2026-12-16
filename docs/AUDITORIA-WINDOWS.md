# LJ-EQ Studio · Auditoría de Windows x64

15 de diciembre de 2026 · Código 0.6.5 · Base [9f02d9d3](https://github.com/LuisJose713/LJ-EQ/commit/9f02d9d3b7981256d69e33ff2f844b43a81d2a7c79a5314a11c43fecb73935dc)

**La primera prioridad es verificar qué efecto procesa la salida de Windows y comprobar que se aplica una sola vez.** El motor propio ya existe. La distribución Hi-Fi también existe en el DSP y en el editor de perfiles. Para escucharla en altavoces físicos falta que Windows conecte el motor a una salida compatible y se confirme el mapa de canales.

Se contrastó la matriz del documento maestro con el [alcance del producto](../native/PRODUCT-SCOPE.md), la implementación, los scripts de instalación y las pruebas. Se inventariaron los 282 archivos de la base de trabajo, excluyendo el ZIP histórico 0.6.0. La revisión de código se concentró en los recorridos de audio, datos y controles. Quedan fuera el PC del propietario, los binarios instalados, el controlador OEM y las ramas de Apple.

## 1. Qué procesa el sonido

| Ruta | Implementación actual | Cómo interpretar el estado |
|---|---|---|
| Salida predeterminada de Windows | [WASAPI loopback](../native/windows/default_output.hpp) mide la mezcla compartida. El [enlace externo](../native/windows/apo_link.hpp) publica el [perfil](../native/include/ljeq/system_profile.hpp) para Equalizer APO cuando el dispositivo lo permite. | Que el medidor se mueva solo demuestra que hay señal. Guardar filtros confirma escritura. La aplicación efectiva requiere verificar el dispositivo y medir el cambio. |
| Cable virtual opcional | [Ruta WASAPI](../native/windows/live_route.hpp) con entrada y salida distintas, canales y frecuencias compatibles. [CablePlayback](../native/include/ljeq/cable_playback.hpp) usa el DSP de LJ-EQ, EQ dinámica y limitador de muestras a −1 dBFS. | La revisión procesada confirma el paso por el motor. Hay que comprobar la ruta completa hasta el dispositivo y descartar un segundo EQ en la salida. |
| APO propio | [Componente COM](../native/windows/apo_com_trial.cpp), [control CAPX](../native/windows/studio_native_route.hpp), diagnóstico y pruebas de laboratorio. La [política de despliegue](../native/include/ljeq/deployment_gate.hpp) condiciona la publicación externa a la identificación de efectos. | Detectar el componente o guardar CAPX no demuestra activación audible. El instalador estándar no lo registra. Quedan la integración OEM, firma, coexistencia y recuperación física. |
| Prueba de señal | El editor genera PCM estéreo interno a 48 kHz, lo procesa y descarta la salida. | Permite comprobar el análisis. No acredita sonido en un DAC. |
| Hi-Fi | [Motor multicanal](../native/include/ljeq/hifi_multichannel.hpp) y [editor de Windows](../native/windows/hifi_workspace_window.hpp) con [borradores independientes](../native/include/ljeq/hifi_workspace.hpp). | El editor calcula la curva seleccionada a 48 kHz. Abrir, cambiar o guardar una configuración deja intacta la salida estéreo. |

### Distribución de altavoces

La entrada Hi-Fi es estéreo. Los dos canales traseros replican la pareja frontal con −6 dB por defecto. El DSP también admite una matriz configurable, EQ maestro y 16 bandas por salida, cruce de graves, nivel, retardo, polaridad, fase de subwoofer, mezcla y protección de picos. La ventana actual expone edición paramétrica y gestión de perfiles. Parte de los controles avanzados sigue en el motor.

| Perfil | Principales | Subwoofers independientes | Salidas físicas necesarias |
|---|---:|---:|---:|
| 2.0 | 2 | 0 | 2 |
| 2.1 | 2 | 1 | 3 |
| 2.2 | 2 | 2 | 4 |
| 4.0 | 4 | 0 | 4 |
| 4.1 | 4 | 1 | 5 |
| 4.2 | 4 | 2 | 6 |

Existe un [adaptador de graves](../native/include/ljeq/bass_output.hpp) que reconoce posiciones FL, FR y LFE en formatos compatibles y silencia las demás. Su uso cubre un subconjunto del problema. Dos subwoofers independientes exigen dos salidas direccionables. Tener una única posición LFE no demuestra esa capacidad.

## 2. Correcciones del rediseño

| Hallazgo | Cambio aplicado | Regresión cubierta |
|---|---|---|
| El gráfico y la ventana separada podían congelar espectros diferentes y repetían mediciones. | Análisis ocupa el gráfico central y utiliza la misma FFT. Curva, Faders, perfil, inspector y ganancia conservan su estado. Se mantienen L/R, zoom, lectura por frecuencia y agujas VU. | [Modelo de análisis](../native/tests/studio_analysis_test.cpp) y [prueba Win32](../native/tests/windows_band_edit_test.cpp). |
| Inspeccionar el espectro podía dejar controles de la curva detrás de la vista. | El cursor y las flechas consultan frecuencias de la FFT. La gráfica de análisis excluye el arrastre y doble clic en filtros ocultos. Las perillas y los faders visibles siguen siendo editables. | Geometría, selección, perfil, etiquetas y controles de historial. La interacción Win32 requiere ejecución nativa. |
| Podían quedar datos anteriores mientras reintentaba el monitor. | Se limpian lecturas al parar el monitor, minimizar o cambiar de salida. El botón y el menú de congelación requieren una captura válida. Congelar la FFT mantiene los medidores en vivo. | Reinicio del flujo, cambio de frecuencia, pérdida de salida y regreso al gráfico. |
| El historial incompleto podía parecer una medición integrada válida. | Se ocultan integrada y LRA ante pérdidas o desbordamiento. Se conservan las ventanas M y S disponibles. Se distinguen silencio y dato inválido, y se omite la correlación en mono. | Indicadores de pérdida, desbordamiento, huecos, muestras inválidas y silencio. |
| La guía anunciaba una descarga que el script desactiva. | Se corrigieron el [README](../README.md) y la [guía de uso](../native/windows/PORTABLE.txt). | Contraste con [Crear-native-installer.cmd](../Crear-native-installer.cmd) y la configuración de CPack. |

Los picos son de muestra. Las agujas aproximan el nivel RMS con referencia de −18 dBFS a 0 VU. El máximo retenido corresponde a las lecturas observadas por la interfaz. La vista ampliada reutiliza los datos publicados por el motor. La corrección no incorpora un segundo lector de audio ni cambia DSP, formatos de perfiles, registro de efectos, versiones o despliegue.

## 3. Estado frente al documento maestro

| Requisitos | Evidencia | Pendiente para cerrar |
|---|---|---|
| EQ-001 a EQ-006 | [Motor](../native/include/ljeq/engine.hpp), banco de 5 a 16 bandas, preamp, Auto Preamp, A/B, enlazado, L/R y M/S. Los tonos medidos coinciden con la curva en memoria. | Verificar cada banda sobre la salida real. El bypass de curva omite EQ estática y preamp de esa curva. La dinámica y el limitador son etapas independientes en la ruta con cable. Comprobar margen en la ruta externa. |
| PR-001 a PR-003 | Presets, archivos .ljeq, sesión, recuperación y [guardado protegido](../native/windows/profile_dialog.hpp). Hi-Fi usa archivos .ljeqhifi separados por distribución y [respaldo](../native/include/ljeq/hifi_storage.hpp). | El diálogo permite abrir y guardar con otro nombre. Faltan acciones directas de renombrar y eliminar. Probar perfiles antiguos, permisos y cierre forzado en Windows. |
| DV-001 a DV-003 y AU-001 | Identificación y seguimiento de salida, comprobación de formato, protección de cambios de dispositivo y separación entre medir, guardar y procesar. | Verificar cambio de dispositivo y aislamiento de curvas. El editor estéreo recupera una sesión común. Vincular un envío al dispositivo no crea una biblioteca de perfiles por salida. |
| AU-002 y AU-003 | Medición interna y procesamiento multicanal en memoria. | Medir latencia de extremo a extremo por equipo y validar posiciones físicas. |
| UI-001 a UI-003 | Consola, vista compacta, escalado y geometría comunes a dibujo e interacción. | Revisar con teclado y ratón en Windows, Direct2D y GDI, a distintas escalas y al mover entre monitores. |
| ST-001 y ST-002 | Continuidad acelerada, pruebas de concurrencia y sanitizadores del núcleo. | Medir memoria, CPU, bloqueos y cortes en una sesión real prolongada. Incluir minimizar, suspender y volver a conectar. |
| IN-001, UP-001, UP-002 y SG-001 | Candidato local 0.6.5, [canal](../downloads/windows/channel.txt) 0.6.0 y [consulta de versión y existencia del ZIP](../native/windows/update_check.hpp). | Verificar instalación limpia, actualización, firma del paquete descargado, reversión y desinstalación. La consulta de disponibilidad no valida el contenido del ZIP. |

## 4. Pruebas de esta revisión

| Comprobación | Resultado | Límite |
|---|---|---|
| CTest en Linux, C++20 Release | 89 de 89 antes y después de las correcciones | Conjunto portátil. Los ejecutables Win32 se comprueban aparte. |
| [Presets](../native/tests/music_presets_test.cpp) y respuesta | 252 tonos. Error máximo observado de 0,0000000968 dB respecto a la curva. 624 combinaciones de género, frecuencia de muestreo y bandas. | PCM calculado en memoria. |
| [Continuidad](../native/tests/cable_playback_test.cpp) | 30 min de PCM estéreo a 48 kHz acelerados. 86.400.000 cuadros, 1.800 ediciones, sin cuadros perdidos ni bloques con saturación. | Lectura síncrona de análisis, sin reloj físico. |
| [Hi-Fi](../native/tests/hifi_multichannel_test.cpp) | Seis distribuciones a 44,1, 48, 96 y 192 kHz. Mapeo, aislamiento, dos subwoofers, retardos, polaridad, protección y recuperación de perfiles. | Banco de pruebas sin altavoces. |
| [Geometría](../native/tests/studio_layout_test.cpp) | 6.912 combinaciones, más comprobaciones compactas. Vista previa con las funciones de dibujo y señal interna. | Renderizado auxiliar con tipografía y controles simulados. |
| ASan y UBSan | 10 de 10, incluidas geometría y análisis. | Detección de fugas desactivada. |
| Herramientas Python | 3 pruebas de medición, 5 de planificación OEM y 6 comprobaciones de estructura del verificador pasaron. | Sin firma ni verificación de un paquete real. |
| Windows x64 | Compilación y enlace cruzados de Studio con y sin diagnóstico, edición de bandas, rutas, perfiles, enlace externo y prueba de propiedades CAPX. | Zig/MinGW, SDK adaptado, API enlazada estáticamente para la comprobación y Shlwapi para CAPX. Faltan MSVC, pruebas ejecutadas en Windows y validación del instalador. |

## 5. Próximos pasos en orden

1. **P0 · Confirmar el EQ en la salida diaria.** Compilar el candidato local y obtener el [diagnóstico de solo lectura](../Diagnosticar-native-audio.ps1). Registrar identificador, formato y efectos. Con señal de referencia a nivel bajo, medir en la salida el cambio de la prueba temporal de −18 dB y el retorno al nivel inicial. Si no cambia o se aproxima a −36 dB, investigar la ruta antes de activar otros efectos.
2. **P0 · Probar recuperación.** Conservar una copia de los perfiles. Alternar entre salida integrada y USB o HDMI, desconectar, reconectar, suspender y reabrir. Verificar que ningún perfil temporal queda activo en otra salida. Repetir durante ocho horas con cambios de bandas, A/B y minimización. Registrar interrupciones y memoria.
3. **P0 · Validar el APO propio por separado.** Ejecutar el [banco COM y PCM](../Validar-apo-propio.ps1). Validar compatibilidad del controlador, coexistencia, firma y restauración antes de sustituir la ruta diaria. Mantener el motor externo existente durante la comprobación independiente.
4. **P1 · Conectar primero 2.1.** Reutilizar el DSP Hi-Fi. Confirmar dispositivo, frecuencia, formato y posiciones frontal izquierda, frontal derecha y Sub 1. Rechazar mapas duplicados o incompletos. Probar cada salida aislada a bajo nivel y detener el envío al perder el dispositivo. Extender a más canales solo con asignaciones comprobadas.
5. **P1 · Cerrar perfiles y mantenimiento.** Reutilizar el diálogo existente, conservar copias al renombrar y comprobar ida y vuelta entre versiones. Ensayar instalación y reversión con el mismo conjunto de perfiles antes de cambiar el canal.

La [guía de medición](REVISION-AUDIO.md) contiene los comandos de reproducción de las pruebas. La ejecución en un equipo Windows y la medición de la señal física siguen abiertas.
