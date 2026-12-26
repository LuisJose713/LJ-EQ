# LJ-EQ Studio · Rutas, bandas y pruebas de audio

Revisión del 14 de diciembre de 2026. Las bases inspeccionadas son [Windows](https://github.com/LuisJose713/LJ-EQ/commit/e210cff9a81ed542dedcfe60262f69b6470e8c21279d83272dfbeac1063bdf08), [macOS](https://github.com/LuisJose713/LJ-EQ/commit/9efca8deed2bd0c854544cdc364992930dc6d120d86d16171ec0601157c9b1f4) e [iOS](https://github.com/LuisJose713/LJ-EQ/commit/15582140ae10b1a1125678216e34565688ae0ade6a198fefae716647d95a8851). Las correcciones se revisan por separado para cada plataforma.

## Qué procesa el audio

| Ruta | Punto de procesamiento | Comprobación |
| --- | --- | --- |
| Windows automático | WASAPI loopback mide la mezcla. Studio escribe la configuración del dispositivo para Equalizer APO cuando la ruta lo permite. | Un archivo guardado acredita la escritura. La prueba temporal de −18 dB permite comprobar el efecto en la salida seleccionada. |
| Windows con cable | CABLE Output → DSP de LJ-EQ → salida física automática o manual. | Verificar que la aplicación fuente envía al cable y que solo se escucha la salida procesada. |
| Windows con APO propio | Componente nativo y transporte de perfiles CAPX en laboratorio. | El host de prueba procesa PCM sintético. El registro, la firma, la coexistencia OEM y la reproducción física se validan por separado. |
| macOS estéreo | Tap privado de Core Audio → DSP → protección estéreo → salida del agregado. | El modo audible requiere comprobación previa. Verificar la revisión procesada, la salida y la restauración al detener. |
| iOS y iPadOS | Archivo local → AVAudioUnitEQ → medición → mezclador de balance → salida. | La disponibilidad de bandas depende de la pista. El audio de otras aplicaciones queda fuera de esta ruta. |

En Windows, **Banda sí** indica que el filtro está habilitado en el editor. **Bypass** omite la ecualización del canal editado. El encabezado de la gráfica identifica la ruta y el pie detalla el dispositivo. Los puntos representan ajustes individuales. La curva muestra la respuesta estática combinada con el preamplificador. Un valor positivo de «Máx. EQ» indica riesgo de saturación y conviene revisar el margen. La medición de la música y la curva calculada son magnitudes distintas.

Para vincular Equalizer APO por primera vez usa **Audio → Ruta de audio → Vincular APO externo**. Revisa el aviso antes de aceptar la escritura en la configuración compartida. **Actualizar vínculo** ofrece la migración de una referencia antigua. El diagnóstico y los escaneos periódicos leen las referencias existentes y respetan las que hayas quitado.

## Windows con VB-CABLE

Con una entrada y una salida estéreo, el [motor de reproducción](../native/include/ljeq/cable_playback.hpp) admite EQ enlazado, L/R y M/S en vivo. En mono solo admite el modo enlazado. La aplicación valida las dos curvas que se usan y los 16 espacios dinámicos antes de publicar el perfil. Si falla algún parámetro se conserva la última revisión válida. Las ediciones rápidas pueden sustituir a otras pendientes. Los cambios se preparan fuera del hilo de audio y se suavizan en el DSP.

El bypass omite los filtros estáticos y el preamp del canal seleccionado. La dinámica global usa un detector estéreo enlazado después de reconstruir L/R. El limitador de picos de muestra tiene techo de −1 dBFS y liberación de 100 ms. No garantiza el techo entre muestras. La gráfica estática excluye la reducción dependiente de la señal. La salida automática con Equalizer APO externo no ejecuta esta dinámica.

El diagnóstico distingue la revisión solicitada de la que terminó su transición sobre PCM. El silencio de arranque mientras se llena el búfer queda fuera de los cortes. Ante una pérdida posterior se ocultan la sonoridad integrada y el rango de la sesión. El nombre del dispositivo se muestra en pantalla y se excluye del diagnóstico copiado.

Con CABLE Input predeterminado, Studio vincula la captura CABLE Output del mismo adaptador y elige un destino físico activo. Prioriza Bluetooth, audífonos, USB y altavoces. Un cambio de dispositivo invalida las búsquedas pendientes. Si una salida falla, se mantiene la alternativa disponible hasta detectar una reconexión. La selección manual permanece fija. El volumen y el silencio de CABLE Input se aplican al flujo de Studio. El porcentaje mostrado corresponde al control del cable, no a una medición acústica.

El puente procesa a la frecuencia del cable. Para mono o estéreo requiere igual número de canales y puede pedir a WASAPI la conversión de frecuencia en la salida compartida. La mezcla de entrada 5.1 a estéreo requiere frecuencias iguales y una disposición compatible de canales.

Después de inicializar ambos clientes, [Studio](../native/windows/live_route.hpp) lee sus [capacidades reales](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getbuffersize) en cuadros. Suma ambas para absorber una entrega tardía de captura mientras el dispositivo de salida solicita otro bloque. Ajusta esa reserva al intervalo de 20 a 60 ms, añade la ventana del filtro y la corrección de reloj y limita el total a 8.192 cuadros. A 192 kHz ese máximo equivale a 42,7 ms. El anillo conserva otros 16.384 cuadros para ráfagas. La reserva puede alargar el arranque y la latencia de la ruta. Estos valores describen la cola interna, sin medir el retardo de extremo a extremo.

Un arranque lento queda sujeto a la detección de inactividad de dos segundos. Tras el primer bloque procesado, el controlador de continuidad y la pantalla usan el mismo recuento de pérdidas, con parada al superar medio segundo de cuadros ausentes acumulados.

## Parámetros y perfiles

- El motor admite de 5 a 31 filtros estáticos. El editor principal ofrece 12, 16, 18, 24, 28 y 31. La dinámica conserva 16 bandas. Los perfiles musicales de 16 bandas usan 25, 38, 58, 90, 140, 220, 340, 530, 820, 1250, 1900, 2900, 4400, 6700, 10300 y 17000 Hz. El primero y el último son estantes de graves y agudos. Los demás son campanas. Q inicial de 1 y pendiente de 0,85. Una distribución plana nueva usa una separación logarítmica entre 40 y 16000 Hz. Redimensionar conserva las bandas existentes y añade centros en los huecos mayores.
- El [motor](../native/include/ljeq/engine.hpp) admite de 20 a 20000 Hz por debajo de Nyquist, ±24 dB por banda, Q de 0,25 a 10, pendiente de 0,1 a 1 y preamplificación de −24 a 0 dB. [Auto Preamp](../native/include/ljeq/headroom.hpp) busca un margen estático de 1 dB y conserva una atenuación previa mayor. Si el realce combinado supera 23 dB, bajar solo el preamplificador puede ser insuficiente.
- El [perfil de escritorio](../native/include/ljeq/profile_codec.hpp) admite cabeceras v1 a v4 y escribe v4. Separa las filas con punto y coma y los campos con coma. La cabecera v4 contiene versión, selección desde cero, bypass, etiqueta, preamp, modo, balance y anchura. Cada fila contiene tipo, habilitación, frecuencia, ganancia, Q y pendiente. El lector valida el documento antes de sustituir el estado. Al guardar un perfil enlazado, Studio utiliza la etiqueta v4 para incluir una suma de comprobación que detecta, entre otros daños, la pérdida de una fila completa. Las versiones previas siguen siendo legibles. La suma no identifica al autor. [LJEQ-STEREO/1 y LJEQ-DYNAMIC/1](../native/include/ljeq/advanced_profile.hpp) incorporan suma de comprobación y validan sus campos adicionales.
- En iOS el perfil local JSON `studio.eq.v1` guarda las 16 ganancias, el preamp, el margen automático, el bypass y el balance opcional. Sus frecuencias fijas son 25, 40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 12500 y 16000 Hz. Copiar las ganancias de escritorio por índice cambiaría las frecuencias.
- [Hi-Fi 4.2](../native/HIFI-MULTICHANNEL.md) designa cuatro salidas principales y dos de graves. Se parte de música estéreo y la pareja trasera replica la señal con atenuación inicial de 6 dB. Hay que verificar el mapa físico de las seis salidas. La ruta automática mono/estéreo de Windows suspende el perfil si detecta un formato multicanal.

### Recuperación de perfiles en Windows

Si la sesión quedó vacía tras una interrupción, Studio puede recuperar la copia válida `.bak` y volver a guardar el archivo principal. Antes de sustituir un archivo principal dañado o una copia de seguridad desconocida, Studio conserva sus bytes en un archivo con el sufijo `.damaged-recovery`. Si ya existe otro contenido, añade una suma de comprobación al nombre. Cuando la conservación falla, se cancela la escritura. Si las dos copias son ilegibles, se mantienen los archivos originales.

## Pruebas reproducibles

Desde la raíz de cada rama de escritorio, con CMake y un compilador C++20, se puede ejecutar la parte portátil.

```sh
cmake -S native -B build-check -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-check --config Release --parallel 4
ctest --test-dir build-check -C Release --output-on-failure --no-tests=error
ctest --test-dir build-check -C Release -V -R native_music_presets
```

La prueba de [perfiles musicales](../native/tests/music_presets_test.cpp) compara 21 frecuencias logarítmicas de 20 Hz a 20 kHz en Rock, Metal y Jazz a 44,1, 48, 96 y 192 kHz. Para cada tono de amplitud 0,025, el motor recibe bloques de hasta 512 cuadros por el canal izquierdo. La prueba descarta 0,5 s y ajusta seno y coseno durante 0,25 s. Verifica silencio a la derecha y compara la ganancia en dB con la curva del editor, con tolerancia de 0,001 dB. Los 252 casos miden la salida de DirectEffect en memoria. No incluyen el controlador ni el DAC.

La [prueba de reproducción con cable](../native/tests/cable_playback_test.cpp) se ejecuta con `ctest --test-dir build-check -C Release -V -R native_cable_playback`. Usa el puente adaptativo en memoria con un tono de 1 kHz en fase y en contrafase, con tolerancia de 0,05 dB a 44,1, 48, 96 y 192 kHz. Comprueba cambios de modo, bypass, dinámica, perfiles inválidos, vaciado del búfer y una ráfaga de 10 001 ediciones durante el procesamiento. No abre dispositivos.

### Continuidad de los graves al editar una banda

El DSP conserva el estado de los filtros que preceden a la primera banda modificada si sus coeficientes y el modo de canales siguen iguales. Guarda ese estado en doble precisión cada 128 cuadros. Para preparar la curva nueva, parte del último estado anterior al comienzo de los 40 ms de historial. Esto puede requerir hasta 127 cuadros adicionales de historial y, con el límite de trabajo por muestra, hasta 43 cuadros más para comenzar la transición (menos de 1 ms a 44,1 kHz). El fundido dura 20 ms. La salida continúa mientras se prepara la curva.

Tras compilar, ejecuta `ctest --test-dir build-check -C Release -V -R native_transition_budget`. La [prueba de transiciones](../native/tests/transition_budget_test.cpp) mantiene una resonancia de 25 Hz con +12 dB y Q de 10. Aplica dos ajustes consecutivos a 6 kHz y 300 Hz en una banda posterior. Compara cada muestra con la mezcla de tres referencias que reciben la señal completa desde el inicio. Exige un error absoluto inferior a 0,000001 en PCM normalizado y silencio tras reiniciar. Cubre mono, estéreo enlazado, L/R y Mid/Side a 44,1, 48, 96 y 192 kHz. El tiempo de transición del DSP se mide por separado de la latencia física.

### Continuidad de la ruta con cable

Desde la raíz del proyecto, tras compilar el destino de pruebas en Windows, ejecutar `build-check\Release\ljeq_cable_playback_test.exe --soak`. La prueba procesa 30 minutos de audio estéreo a 48 kHz en bloques de 480 cuadros. Alterna modos cada segundo, con 16 filtros estáticos por curva y 16 bandas dinámicas. Comprueba las 1.800 ediciones, los 86.400.000 cuadros, las muestras finitas, el techo del limitador, la presencia de señal tras el arranque y las pérdidas en los búferes de audio y análisis. El lector de mediciones se ejecuta de forma síncrona. La prueba es acelerada y queda pendiente medir la latencia y el consumo de Studio en tiempo real.

El monitor automático revisa el dispositivo predeterminado aproximadamente cada 400 ms con la ventana visible o 500 ms al minimizar. En ambos estados vuelve a consultar el formato completo y los efectos cada tres segundos. Si cambia la mezcla, se descarta la lectura anterior y se vuelve a identificar la salida. Una pérdida temporal del medidor por sí sola no prueba que se haya perdido el efecto.

## Aceptación pendiente en equipos reales

Con VB-CABLE, reproducir una fuente conocida a volumen bajo, desactivar «Escuchar este dispositivo» y verificar la salida elegida. Probar un recorte solo a la izquierda, una fuente mono duplicada con Mid atenuado y una banda dinámica. Comparar A/B, minimizar y restaurar. En automático, desconectar los audífonos y comprobar el paso a los altavoces a volumen bajo. Reconectarlos, activar Bluetooth y confirmar el orden de prioridad. Probar el silencio de CABLE Input, el volumen y la reanudación minimizado. En selección manual, desconectar la salida y comprobar que la ruta se detiene. Verificar que una parada manual se respete hasta elegir «Usar salida automática» o reiniciar Studio.


1. En Windows, con volumen bajo y reproducción compartida, comprobar la salida, el enlace y las mejoras. Iniciar el diagnóstico y cambiar de dispositivo antes de confirmar. Debe cancelarse sin aplicar atenuación a la nueva salida. Repetir sin cambiar de dispositivo y comprobar la restauración a los ocho segundos.
2. Interrumpir el formato y regresar al mismo dispositivo estéreo a 48 kHz. Debe recuperarse el perfil tras detectar el formato válido. Comprobar también mono, L/R, M/S y la transición a seis canales. Registrar dispositivo, formato, versión y resultado audible.
3. Revisar los cinco menús con ratón y teclado en Full HD, QHD y UHD al 100 %, 125 %, 150 % y 200 %. Comprobar los iconos, el foco, los atajos y el cambio de monitor. Los ensayos geométricos no sustituyen esta revisión.
4. En Mac, comprobar el aviso de limitación, detener la ruta, desconectar y reconectar el dispositivo y verificar que vuelve la salida original. En iOS, alternar archivos de 22.050 y 48.000 Hz con la banda de 16 kHz realzada, comprobar el volumen y probar interrupciones.
5. Antes de distribuir, medir latencia, consumo y continuidad durante una sesión prolongada, verificar instalación limpia y recuperación de perfiles, y comprobar firmas y reversión. Esta revisión mantiene el canal de descarga actual.

### Margen de reproducción con realces intensos

LJ-EQ calcula la respuesta conjunta de los filtros activos al iniciar y al aceptar cada edición. Comparten el cálculo la ruta CABLE, la exportación hacia Equalizer APO y el APO propio de laboratorio. Usa la frecuencia de muestreo de la ruta, los centros de banda, los extremos y una malla logarítmica entre 20 Hz y 20 kHz. Explora también ambos extremos fuera de esa banda y refina los máximos locales entre muestras. El cálculo se ejecuta fuera del hilo de audio. Las bandas neutras se omiten en el procesamiento de muestras.

Si el pico estimado supera 0 dB con el preamplificador elegido, se aplica a la copia de reproducción una atenuación adicional con hasta 1 dB de margen. Los canales enlazados comparten el ajuste. En L/R y M/S se usa la mayor reducción necesaria para ambos canales y se respeta el bypass. La atenuación de reproducción es independiente del límite de −24 dB del preamplificador editable. La curva guardada, el volumen de Windows y los recortes sin realce se conservan. Los realces grandes pueden reducir el nivel global. El indicador Margen de CABLE informa de la atenuación adicional.

La estimación estática no garantiza ausencia de saturación. El limitador de CABLE sigue protegiendo los transitorios. La prueba native_cable_playback combina 50 Hz y 1 kHz, cambia un estante de graves de +18 dB a −18 dB y alterna realces y recortes cada 10 ms. Verifica continuidad de PCM, picos y recuperación del limitador a 44,1, 48, 96 y 192 kHz. No mide el dispositivo físico, su controlador ni el tiempo de recarga de Equalizer APO.

### APO propio en laboratorio

El APO calcula la atenuación a partir del perfil CAPX original y la frecuencia real del flujo. Al reiniciar, recupera la última curva aceptada y su atenuación, incluso si el audio todavía no había recibido esa edición. Un perfil rechazado conserva el estado anterior. Los detectores de graves adaptativos reciben el audio después del ajuste estático.

Sin protección entre muestras configurada, el APO propio limita picos de muestra a 0 dBFS con ganancia estéreo enlazada, recuperación de 100 ms y sin retardo adicional. Así se conserva el nivel de una señal plana que llega a escala completa. Si se configura la protección entre muestras, esta conserva su techo y su retardo y sustituye al limitador de muestras. La ruta CABLE mantiene su techo de −1 dBFS.

La [prueba del host nativo](../native/tests/native_profile_test.cpp) usa dos realces de +18 dB a 50 Hz y comprueba una atenuación de 37 dB, la forma de onda, los cambios en vivo, el reinicio y el bypass. También envía un perfil de graves adaptativos codificado para una salida simulada. Se ejecuta con `ctest --test-dir build-check -C Release -V -R native_apo_profile` o durante la validación local del APO. Trabaja con PCM sintético en memoria. La activación en Windows sigue pendiente de firma, integración específica del dispositivo y validación física.
