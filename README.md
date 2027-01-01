# LJ-EQ Studio

**Proyecto de uso personal.** LJ-EQ se desarrolla para el entorno de audio, los equipos y las necesidades de su propietario. No tiene como objetivo convertirse en un producto comercial, ofrecer soporte a terceros ni mantener un canal de distribución pública. Las compilaciones e instaladores se consideran artefactos personales de prueba/uso.

Ecualizador paramétrico nativo C++20 para Windows x64. De 12 a 31 bandas en el editor principal, DSP de doble precisión y perfiles locales.

Elige un **modo de escucha** en la barra superior o en **Audio → Modo de escucha**. **Música** es el principal y conserva tu sesión anterior. **Juego** atenúa los graves profundos y realza el detalle. **Películas** refuerza graves y diálogos. **Voz** destaca el habla en pódcast y llamadas.

Cada modo guarda su curva, sus bandas y su preamp. Studio abre el último modo usado. Durante la sesión, cada modo conserva también su propio historial y su comparación A/B. En Juego, Películas y Voz puedes elegir **Restaurar curva del modo** y deshacer el cambio con **Ctrl+Z**.

**Antes de escuchar**, baja el volumen. Los presets nuevos calculan el preamplificador con la respuesta conjunta de los filtros. Algunas curvas de 31 bandas pueden sonar bastante más fuertes. Abrir un perfil guardado conserva sus valores.

Puedes usar el mismo paquete en tus PC propios, sin activación. Cada equipo guarda sus ajustes en `%LOCALAPPDATA%\LJ-EQ`. En instalaciones nuevas, las consultas de actualización son manuales. Si quieres que Studio se abra al iniciar sesión, activa **Configuración → Iniciar con Windows · minimizado**.

Los botones de las esquinas superiores permiten ocultar y recuperar la barra izquierda (**F9**) y el panel de banda derecho (**F8**) por separado. La curva y los faders aprovechan el espacio libre. También puedes elegir los paneles en **Configuración → Personalizar espacio de trabajo**. LJ-EQ recuerda ambas elecciones al reiniciar y al guardar tu espacio. **F11** controla por separado la vista de solo curva al reducir la ventana.

El selector ofrece **12, 16, 18, 24, 28 y 31 bandas**. Studio intenta conservar la respuesta al redistribuir los filtros. Con **Edición → Bloquear banda** o el menú del nodo, proteges frecuencia, ganancia, Q, pendiente, tipo y estado. El bloqueo sigue al filtro cuando cambia de posición. Si faltan espacios para los filtros protegidos, la curva se conserva. **Ctrl+Z** deshace el cambio. Los bloqueos se guardan por canal y perfil.

### Escucha y rendimiento en la versión 10.4

- **Herramientas → Verificar curva de Windows** compara la entrada con la salida en 16 bandas. Con música de espectro amplio, una sola salida y EQ estéreo estática, muestra cuántas bandas tienen señal y el error RMS en dB al descontar el volumen general. Requiere 40 pares de espectros y 8 bandas útiles. La lectura se reinicia al cambiar de perfil o de salida. Una curva plana no permite confirmar el efecto.
- **Audio → Modo de escucha → Asignar aplicación a este modo** vincula hasta 16 nombres de ejecutable con Música, Juego, Películas o Voz. Después de dos segundos de actividad se cambia el modo de toda la salida predeterminada. Si dos aplicaciones piden modos distintos se conserva la selección. Tras tres segundos sin sesiones asignadas se recupera el último modo manual. Para desactivar la función, elimina las asignaciones en el mismo menú. Sin reglas, Studio omite esta consulta.
- **Archivo → Importar AutoEQ** acepta archivos locales de filtros PK, LSC y HSC compatibles, o GraphicEQ. Para GraphicEQ se aproxima la curva con 31 bandas y se rechaza si el error estimado de forma supera 3 dB. Revisa el preamp y los filtros antes de aplicar. Puedes deshacer con **Ctrl+Z**.
- **Herramientas → Medir sala** usa la salida predeterminada y el micrófono durante ocho segundos tras pulsar **Medir**. Reproduce música por los altavoces y sitúa el micrófono en el punto de escucha. Studio propone hasta tres recortes de graves de 3 dB como máximo por banda. La estimación incluye la respuesta del micrófono. La captura se procesa en memoria. Puedes cancelar o descartar la propuesta.
- **Audio → Fase lineal** es opcional y requiere Equalizer APO vinculado en mezcla final, estéreo enlazado, imagen neutra y filtros estáticos. El FIR añade 4096 muestras a 48 kHz, unos 85 ms. El gráfico descuenta el retardo fijo. Los filtros muy estrechos pueden diferir de la curva objetivo. Para juegos, conserva la fase mínima. **Archivo → Salir de LJ-EQ** restaura la fase mínima. Minimizar a la bandeja mantiene el filtro.
- **Audio → APO propio · Limitador True Peak 4×** permite ajustar el techo de −12 a 0 dB y la liberación de 10 a 1000 ms. Se guarda un borrador por dispositivo. En una prueba nativa con CAPX verificado puedes confirmar el envío para el siguiente inicio del flujo. Al activarlo añade 31 muestras. El cálculo utiliza el interpolador del medidor 4×. La ruta con Equalizer APO mantiene sus propios controles de nivel.
- El motor x64 procesa los dos canales en paralelo en doble precisión. Al minimizar, Studio libera las superficies de la ventana y detiene el análisis visual. Mantiene la gestión de perfiles y de la ruta de audio.

### Medición y escucha en la versión 10.3

- **Ver → True Peak y LUFS** muestra el máximo estimado con sobremuestreo 4× en dBTP y la sonoridad momentánea, de corto plazo e integrada. Pulsa **CLIP** para reiniciar el máximo. Las lecturas sin señal suficiente quedan vacías.
- **Ver → Espectro IN / OUT** superpone la señal de las aplicaciones al espectro de salida. IN se oculta si Windows no permite aislar esa salida. Las dos capturas tienen relojes independientes.
- **Auto Gain** compara A y B sobre los mismos segundos de audio de entrada en estéreo enlazado, sin dinámica ni cambios de imagen estéreo. **LUFS** indica una medición fija. **Est.** indica una estimación. La compensación solo atenúa la curva más fuerte y queda fuera del perfil guardado.
- **Δ Delta** permite escuchar la diferencia en una salida estéreo vinculada o con el APO propio compatible. El instalador normal de Studio no instala el APO propio. En esa ruta la escucha temporal caduca si el editor deja de renovarla. En Equalizer APO, tras un cierre inesperado, vuelve a abrir Studio con la salida vinculada para restablecer la curva normal.
- **Archivo → Guardar perfil de esta salida** guarda la curva para esa salida y el modo actual. Música mantiene los perfiles anteriores. Activa la carga automática en **Audio** para buscar el perfil al cambiar de salida o de modo. Si falta o es incompatible, se mantiene la curva del modo.
- Durante la edición se guardan borradores de recuperación por modo. Al volver a abrir Studio, se usa el último borrador válido si la sesión original sigue intacta. Al minimizar se detienen las capturas de análisis y se mantiene el control de la salida.

La EQ dinámica y el espacio Hi-Fi multicanal mantienen 16 bandas. La ABI 3 amplía el tamaño de los ajustes. Actualiza el ejecutable y la DLL juntos.

La [definición de uso personal](docs/PERSONAL-USE.md) fija las prioridades y los límites del proyecto. La [auditoría de Windows](docs/AUDITORIA-WINDOWS.md) detalla las funciones verificadas, el estado de cada ruta y las pruebas pendientes en hardware. Consulta la [guía de rutas, bandas y pruebas de audio](docs/REVISION-AUDIO.md) para interpretar el estado de Windows, comparar los perfiles y reproducir la medición de 252 tonos. Las ediciones de [macOS](https://github.com/LuisJose713/LJ-EQ/tree/development/macos-native/native/macos) e [iOS](https://github.com/LuisJose713/LJ-EQ/tree/feature/ios-studio-mvp/ios) se desarrollan en ramas independientes.

## Versiones

- El código actual corresponde a la **v10.4.0** según [native/VERSION](native/VERSION).
- **Descarga pública anterior:** [Studio 0.6.0 ZIP](downloads/windows/LJ-EQ-Studio-0.6.0-x64.zip). Se conserva como archivo histórico; no representa una promesa de soporte ni un canal de publicación activa.

## Construir en Windows

`.\Crear-native-installer.cmd --verify-only` compila los componentes y los ejecutables internos de prueba en `native-audit-build`, y ejecuta CTest. Omite el ejecutable de Studio, el empaquetado y la instalación. No requiere NSIS.

Antes de reinstalar, guarda una copia de `%LOCALAPPDATA%\LJ-EQ` y del paquete anterior. Usa **Archivo → Salir de LJ-EQ**. Cerrar la ventana puede dejar el proceso en la bandeja. El instalador exige una carpeta vacía para la primera instalación y confirmación para reemplazar los archivos de una instalación registrada. Las instalaciones silenciosas de reemplazo se rechazan.

Abre Developer PowerShell de Visual Studio con CMake y SDK de Windows. El script detecta NSIS y lo reutiliza; si falta, instala el paquete `NSIS.NSIS` mediante WinGet (Microsoft App Installer) y localiza `makensis.exe` sin reiniciar la consola. La primera instalación puede necesitar Internet y autorización UAC. NSIS solo se usa para construir el Setup, no para ejecutar Studio:

```powershell
.\Crear-native-installer.cmd
```

El script compila Studio, ejecuta las pruebas y genera el instalador personal sin firma en `native-packages`. El modo normal comprueba la salida sin cambiarla y abre el asistente de instalación con UAC, incluso si falta el APO o no hay dispositivos conectados. Studio vuelve a detectar las salidas al arrancar. La sustitución de una instalación anterior requiere confirmación. Si usas una versión que controla otro motor, conserva su instalador y tus perfiles para poder volver a ella.

Con `.\Crear-native-installer.cmd --build-only` solo se genera el instalador. El modo especial `--apo-usb` exige verificar el registro del par firmado y la salida antes de abrir el asistente.

`.\Firmar-actualizacion-privada.ps1 -CheckOnly` comprueba la identidad de firma privada de Studio, la confianza local y SignTool sin crear certificados. El modo opcional `--sign-private` del script de instalación exige esa identidad, ejecuta las pruebas y verifica la firma de la copia privada. La firma privada de Studio no habilita el controlador de audio ni acredita la confianza en otros equipos.

## Audio de Windows con LJ-EQ Native y Equalizer APO

**Audio → Ruta de audio** muestra el estado de los dos motores para la salida actual. Studio envía la curva a uno solo. En una salida con LJ-EQ Native integrado y aislado puedes elegir **Probar nativo**. El instalador normal incluye el DSP de LJ-EQ y conserva los efectos instalados en Windows. El registro del APO propio se realiza por separado.

Si la prueba nativa se interrumpe, Studio espera a que termine la escritura del perfil nativo. Comprueba dos veces que la salida predeterminada, el formato y la etapa de Equalizer APO coincidan y que el APO propio esté ausente. Entonces vuelve al modo normal y retoma el vínculo existente, incluso con la ventana minimizada. Si quitaste el vínculo, solo puedes recuperarlo con **Vincular**. Una detección incompleta o la presencia simultánea de los dos efectos bloquea el envío.

**Detección automática de salidas.** Al abrirse en cada PC, Studio consulta las salidas de reproducción disponibles. Actualiza la lista al conectar, desconectar o cambiar un dispositivo. La barra inferior muestra la salida que mide Studio. En **Audio → Ruta de audio** puedes ver todas las salidas, cuál es la predeterminada de Windows y cuáles tienen señal. El resumen de la comprobación previa del instalador también muestra la lista.

Si una aplicación reproduce en otra salida, el monitor sigue la señal estable. Si varias tienen señal, da prioridad a la predeterminada cuando está entre ellas. Tras una pausa prolongada vuelve a la predeterminada. Si Windows no proporciona un medidor, **Sesión activa** indica que una aplicación abrió una sesión de reproducción. Una sesión puede estar en silencio. El tipo de conector depende de los datos del controlador, especialmente cuando el equipo comparte un conector entre altavoces y audífonos.

La detección respeta el volumen y las rutas de Windows. El control del APO sigue ligado a la salida predeterminada verificada. Durante la prueba nativa, el monitor permanece en esa salida y la lista sigue mostrando la actividad de las demás.

**Recuperar la ecualización con Equalizer APO ya instalado.** Al abrir Studio se recupera el vínculo de una versión anterior si la salida física predeterminada usa ese efecto, tiene las mejoras habilitadas y está libre del APO de LJ-EQ. Studio verifica la salida, la etapa, la configuración y la identidad del perfil antes de enviar cambios. Con dos etapas disponibles, solo ecualiza la mezcla final.

Si aparece **Falta vincular**, abre **Audio → Ruta de audio → Vincular**. Studio conserva la configuración existente y guarda una copia antes de agregar la referencia a su perfil. No instala controladores ni modifica los efectos del fabricante. Con **Reenviar** puedes volver a publicar la curva después de corregir un problema de escritura.

**Curva enviada** confirma que Studio escribió y leyó el perfil. Comprueba el sonido a volumen bajo, con música en la salida predeterminada y en modo compartido. Baja el preamplificador 12 dB y vuelve al ajuste anterior. El respaldo aplica las bandas estáticas y el preamplificador con margen automático para realces. La dinámica, el limitador de muestras y el espacio del motor propio requieren la ruta nativa. Si la salida no dispone de un efecto compatible, Studio permite editar perfiles y medir la señal.

**Cerrar la ventana y seguir escuchando.** En uso normal, la **X** y **Alt+F4** dejan Studio en segundo plano. Para abrirlo otra vez, pulsa el icono junto al reloj o ejecuta el acceso directo. Si la bandeja no está disponible, la ventana queda minimizada en la barra de tareas.

**Salir por completo.** Usa **Archivo → Salir de LJ-EQ**. Studio conserva la salida que seleccionaste en Windows.

El proceso de compilación del instalador también construye el APO propio con memoria DSP bloqueada mediante VirtualLock y ejecuta las pruebas COM, CAPX y PCM de laboratorio junto con las pruebas de Studio. Si fallan, no se genera un nuevo Setup. El DLL queda en `native-installer-build/Release`, separado del instalador; el candidato incluye el diagnóstico de solo lectura y deja fuera el registro y la instalación del APO propio experimental. Para generar el EXE de Studio basta el SDK de Windows junto con las herramientas de compilación anteriores. El WDK y las herramientas de catálogos se reservan para las pruebas del componente de audio.

Para un ZIP portátil, ejecuta `.\Validar-native-windows.cmd`. Extrae todo y abre `ljeq_editor_preview.exe` junto a `ljeq_native.dll`.

## APO propio: validación local independiente

En Developer PowerShell de Visual Studio ejecuta:

```powershell
.\Validar-apo-propio.ps1
```

Compila el DLL propio x64 con el SDK, ejecuta las pruebas COM, CAPX y PCM con memoria DSP bloqueada en el host de laboratorio, e informa el SHA-256. No crea el EXE de Studio ni modifica dispositivos. Para validar el INF con tu WDK instalado, añade `-InfVerif 'ruta\infverif.exe' -ValidateInfOnly`; para generar también el catálogo de laboratorio, añade `-InfVerif 'ruta\infverif.exe' -Inf2Cat 'ruta\inf2cat.exe'`. Solo se ejecutan herramientas con firma Microsoft válida. El resultado es un componente de laboratorio, no un controlador firmado o instalable en la salida física. La integración OEM y la autorización de firma/activación se verifican por separado.

### Firma privada para tu salida USB

Con el SDK y el WDK instalados, selecciona la salida USB y ejecuta en Developer PowerShell desde la raíz del repositorio limpio.

```powershell
.\Preparar-APO-privado.ps1 -Usb
```

Se compila y prueba una sola vez. Tras verificar el dispositivo y los archivos, se firma una copia de la DLL, se regenera el catálogo del componente y se firman ambos catálogos con la misma identidad privada. El proceso conserva el CAB original. Crea o reutiliza una clave local en el almacén personal del usuario. No requiere Azure, no agrega raíces de confianza y no instala nada. Los resultados quedan en `%LOCALAPPDATA%\LJ-EQ Studio\PrivateAPO`, junto a `STATUS.txt` y los hashes.

La firma privada sirve para comprobar el paquete en desarrollo. Windows puede rechazar la cadena local. No instales estos archivos en el PC de uso diario. La firma compatible con el entorno de audio protegido y la prueba física siguen pendientes.

### Prueba aislada desde Studio

En Windows x64 con el APO de LJ-EQ ya integrado, abre **Audio → Ruta de audio**. Studio habilita **Probar nativo** únicamente en una salida compatible y aislada. La opción `--native-apo-lab` requiere la misma verificación. El programa revalida la salida, los efectos y el formato antes de escribir el perfil CAPX. Un perfil guardado no confirma que el audio haya pasado por el efecto.

El diagnóstico general solo solicita lectura. Studio y `ljeq_apo_preflight.exe --lab-ready` comprueban además si Windows permite abrir el almacén de LJ-EQ para editarlo. Solo lo hacen tras validar la salida aislada y cierran el almacén sin guardar cambios. Si Windows permite leer y deniega editar, Studio mantiene deshabilitada la prueba. Puedes instalar el editor igualmente. La comprobación solo vale para el proceso que la ejecuta. No confirma que la curva se haya guardado ni que el APO esté procesando audio.

Usa Studio y el APO de la misma compilación para probar la curva y las 16
bandas dinámicas en una sola actualización. Al volver a un perfil sin
dinámica, Studio limpia las bandas anteriores. La protección de picos se
configura por separado al abrir el flujo. Usa volumen bajo y, antes de
cerrar, activa **Audio → Bypass de efectos** y comprueba en Estado del audio
que quedó guardado. Esta opción omite la EQ, el preamplificador, la dinámica,
el balance, la anchura y el espacio de ambos canales. Conserva la protección
de picos y su latencia. El perfil CAPX guarda tanto la curva como el estado de
bypass. Desmarca la opción en la prueba nativa para recuperar los efectos.
El botón Bypass del canal conserva su función independiente. Un cambio de dispositivo, formato o efecto termina
la autorización de esa sesión. Para iniciar otra prueba usa **Probar nativo** cuando la salida vuelva a ser compatible. Faltan la integración firmada para la salida y la prueba de reproducción en el equipo.

## Diagnóstico del controlador físico

Con los audífonos seleccionados en Windows, ejecuta `.\Diagnosticar-native-audio.ps1` después de compilar el candidato. Lee el dispositivo, el formato, los efectos y la identidad del INF OEM sin modificar el sistema. El informe permite preparar la extensión específica, pero no autoriza instalarla.

Para preparar la integración del APO propio con el controlador activo, ejecuta
`.\Preparar-integracion-native.ps1` con la salida física seleccionada.
El script reúne el preflight, la identidad del dispositivo MEDIA, copias de
los INF encontrados y las interfaces PnP. Revalida la salida y el controlador;
si encuentra InfVerif e Inf2Cat de Microsoft con firma válida, también genera
el componente de laboratorio sin firmar. El resultado queda en
`%LOCALAPPDATA%\LJ-EQ Studio\IntegrationReview`. No instala ni registra
controladores, no cambia el audio y no transmite los informes. Los informes
pueden contener identificadores: compartir solo de forma privada.
No es una extensión OEM lista para instalar.

### Revisión conjunta para USB Audio 2.0 en Windows x64

Selecciona la salida USB física como predeterminada. Con el WDK instalado,
ejecuta desde Developer PowerShell y un repositorio limpio lo siguiente.

```powershell
.\Preparar-integracion-native.ps1 -PrepareUsbSubmission
```

El comando compila y prueba el APO. Exige el controlador `usbaudio2.inf`
y una única coincidencia de modelo, revisión e interfaz. Comprueba los
dos paquetes con el WDK y genera un CAB local con carpetas separadas para
el componente y la extensión USB. Verifica sus seis archivos tras extraerlos
y vuelve a comparar el dispositivo y los efectos con el estado inicial.
Si falla algún paso, descarta el CAB de esa revisión y consulta el
`STATUS.txt` de la carpeta principal de revisión.

El CAB queda sin firmar. No lo instales. El comando no descarga herramientas,
no modifica la configuración de audio y no envía archivos. La comparación
del estado inicial deja constancia de los ajustes observados. La restauración
real y la escucha en el dispositivo siguen pendientes.

### Firma del CAB para pruebas privadas

La preparación deja los archivos del componente y la extensión en dos carpetas
internas del CAB, `LJEQApoComponent` y `LJEQUsbRenderExtension`. Conserva el
CAB original, los archivos probados y sus hashes antes de firmar una copia.
El paquete necesita una cuenta autorizada del programa de hardware y un
certificado EV vigente asociado para la
[atestación de pruebas de Microsoft](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/driver-signing-offerings).
La [política de firma](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs)
permite utilizar para el envío un certificado Authenticode registrado en esa cuenta.

El script `Firmar-envio-APO.ps1` admite el parámetro opcional `-TimestampUrl`
con la dirección HTTP o HTTPS del servicio RFC 3161 elegido por el titular.
Sin él, el script conserva la firma local sin solicitar sello de tiempo.
Al indicarlo, SignTool solicita el sello SHA-256 al proveedor y comprueba su
presencia. Un error o una advertencia de verificación detiene la preparación.
El informe registra la huella del certificado de la autoridad de tiempo.
El script acepta `-WhatIf` para revisar la operación sin firmar ni solicitar
el sello. La carga a Partner Center es independiente. La firma del CAB por sí
sola deja pendiente la aceptación de PETrust y la prueba en el dispositivo.

### Verificar el componente y la extensión USB firmados

Cuando recibas ambos paquetes firmados, `native/windows/verify-apo-package.ps1`
puede comprobarlos juntos sin instalar nada. Conserva los dos hashes INF y el de
la DLL original de la revisión conjunta. Obtén por separado los hashes revisados
de la DLL firmada y de los dos catálogos devueltos. No uses los hashes de los
catálogos sin firmar ni calcules los valores de referencia desde la carpeta a verificar.

Con las rutas, el identificador USB exacto y los hashes ya revisados en las
variables correspondientes, ejecuta el verificador desde la raíz del proyecto.

```powershell
$paquetes = @{
    PackageDirectory = $carpetaComponenteFirmado
    SignTool = $rutaSignTool
    InfVerif = $rutaInfVerif
    TestedUnsignedDll = $dllProbadaSinFirma
    ExpectedUnsignedDllSha256 = $hashDllProbada
    ExpectedInfSha256 = $hashInfComponenteOriginal
    ExpectedCatalogSha256 = $hashCatalogoComponenteFirmado
    ExpectedDllSha256 = $hashDllFirmada
    UsbExtensionDirectory = $carpetaExtensionFirmada
    ExpectedUsbHardwareId = $idUsbRevisado
    ExpectedUsbInfSha256 = $hashInfExtensionOriginal
    ExpectedUsbCatalogSha256 = $hashCatalogoExtensionFirmado
}
& .\native\windows\verify-apo-package.ps1 @paquetes
```

Los cuatro últimos parámetros se usan juntos. Al omitirlos se verifica solo el
componente. La revisión compara el INF de la extensión con la plantilla del
proyecto y exige la misma versión que el componente. Comprueba la firma y la
pertenencia de cada archivo a su catálogo. No inspecciona el dispositivo en vivo,
no demuestra PETrust y no autoriza la instalación.

### Primera instalación del APO propio en USB Audio 2.0

La opción `--apo-usb` del comando de compilación registra el par firmado mediante
[PnPUtil](https://learn.microsoft.com/windows-hardware/drivers/devtest/pnputil-command-syntax)
antes de abrir Setup. Es una vía experimental para Windows 11 x64 desde la compilación
22621. El ejecutable de Setup por sí solo sigue instalando únicamente Studio y su DSP.
El modo normal y `--build-only` mantienen los controladores actuales.

Usa esta vía únicamente con los dos paquetes devueltos por Microsoft, tras revisar la
aceptación de PETrust, el alcance del dispositivo y la recuperación del controlador.
Una firma de desarrollo, un CAB o los archivos sin firmar no sirven para instalar.
La verificación local de firmas y catálogos no acredita por sí sola PETrust.
El INF de la extensión corresponde a una revisión e interfaz de hardware USB
concretas. Windows puede aplicarlo también a futuras conexiones de ese modelo.
Esta vía no cubre Bluetooth, Realtek ni otras interfaces USB.

1. La revisión conjunta con `-PrepareUsbSubmission` deja un `apo-usb.json` privado junto
   al informe. Guarda los originales y el estado inicial en sus rutas. Los identificadores de
   dispositivo son privados. Mantén el mismo código y usa Windows PowerShell de 64 bits
   tanto para la captura como para la comparación.
2. Coloca las dos carpetas firmadas en las rutas `ComponentDirectory` y `ExtensionDirectory`
   de la revisión, o ajusta esas rutas locales. Completa `SignedDllSha256`,
   `ComponentCatalogSha256` y `ExtensionCatalogSha256` con las tres huellas verificadas
   por separado. Copia ese JSON a `native-packages\apo-usb.json`. Las huellas de los
   INF, el controlador base, la DLL original y la captura deben permanecer intactas.
3. Con el mismo dispositivo USB como salida predeterminada, cierra Studio por completo y
   deja en pausa el audio. La instalación puede interrumpir la reproducción. Para
   comprobar el par sin modificar dispositivos, desde la raíz del proyecto ejecuta

```powershell
.\Crear-native-installer.cmd --build-only
.\native\windows\install-apo-package.ps1 -Plan .\native-packages\apo-usb.json
```

4. Para instalar el par y después abrir Setup, ejecuta

```powershell
.\Crear-native-installer.cmd --apo-usb
```

El asistente comprueba la topología de altavoz, el controlador `usbaudio2.inf`,
la identidad de la salida, el formato y la ausencia de conflictos. Solo PnPUtil y
Setup solicitan elevación. Se prepara el componente antes de aplicar la extensión.
Si Windows devuelve 3010, la instalación queda pendiente. Tras reiniciar, el
mismo comando identifica el par exacto sin duplicarlo. Una extensión sin componente
verificable o una versión distinta bloquean la operación.

Si falla la comprobación del registro, se intenta retirar en orden inverso solo
los paquetes nuevos identificados en esa ejecución. Si cambió la identidad o Windows
deniega la operación, se informa de la reversión pendiente. No hay borrado forzado,
reinicio automático, cambios de protección ni retirada de efectos ajenos.
La comparación final comprueba la identidad y los valores FX capturados. No restaura
una copia completa del sistema. El desinstalador del editor no retira los paquetes PnP.

La comprobación final exige un único LJ-EQ en la cadena inspeccionada, acceso CAPX
y un solo efecto de ecualización habilitado declarado en la sesión compartida.
La detección del tipo EQ no identifica por sí sola al proveedor. Para enviar una
curva hay que usar **Audio → Ruta de audio → Probar nativo**. La comprobación de una
variación conocida en la señal de salida sigue siendo una prueba física independiente.

`Preparar-actualizacion.ps1 -Novedades "Descripción"` prepara solo un candidato local y sus hashes; el canal público permanece reservado a la publicación verificada.

## Retención de picos en Windows

Con el espectro visible y la vista de fase desactivada, abre **Configuración → Retener picos del espectro · 1,5 s**. La línea ámbar conserva el máximo de cada frecuencia mostrada durante 1,5 segundos de audio y luego desciende a 12 dB por segundo. La línea azul sigue la señal en vivo. Los máximos se calculan sobre los cuadros mostrados, por lo que un transitorio entre dos cuadros puede pasar inadvertido.

En la ventana completa, elige **Configuración → Congelar espectro**. Si hay señal suficiente y la captura está completa, el indicador FFT bajo la gráfica muestra la frecuencia del máximo entre 20 Hz y 20 kHz y su nivel en dBFS. Haz clic en **→ Banda** para seleccionar el filtro activo más cercano en la escala logarítmica. La selección conserva la ganancia y la frecuencia. La precisión depende de la resolución de la FFT. Un pico forma parte de la música y por sí solo no indica que haya que corregirlo.

La opción de retener picos se inicia desactivada en cada sesión. **Congelar espectro** detiene las dos líneas. Al reanudar o cambiar de salida se empieza una medición nueva. Estos controles solo afectan al gráfico.

## Protección de graves en el APO propio

Al realzar varias bandas, el motor calcula la respuesta conjunta y ajusta el margen de reproducción sin cambiar el perfil guardado. Un refuerzo grande puede bajar el volumen general para dejar espacio a los graves.

Si la señal aún supera el máximo, el limitador de muestras ajusta ambos canales a la vez. Cuando detecta picos consecutivos de nivel casi idéntico separados entre 2,5 y 25 ms, mantiene la reducción durante el intervalo medido. Así evita que la ganancia suba y baje dentro de una nota grave sostenida. Un pico mayor recibe protección inmediata. El proceso no añade retardo al audio.

Esta protección actúa sobre las muestras digitales. Los picos entre muestras requieren el modo específico de sobremuestreo, que añade 31 muestras de retardo. El volumen máximo sin distorsión también depende de los audífonos y del amplificador.

## Audio y límites

- WASAPI mide la mezcla compartida. Las aplicaciones que salen por modo exclusivo quedan fuera de esta prueba.
- Hi-Fi permite editar perfiles de distribución de altavoces 2.0, 2.1, 2.2, 4.0, 4.1 y 4.2. La asignación a salidas físicas está pendiente.
- El APO procesa la curva enlazada, los modos L/R y M/S estéreo y las 16 bandas dinámicas. La prueba interna utiliza PCM sintético sin reproducirlo.
- APO propio: banco COM/CAPX probado en laboratorio. Sin paquete firmado, extensión OEM verificada ni aceptación física, no se activa ni sustituye el motor existente.
- En la prueba nativa con EQ enlazado y acceso CAPX volátil, mover Bass Boost o Fidelidad solicita cinco segundos de escucha por ajuste. Original permite comparar. Cancelar pide volver al perfil anterior. El motor vuelve automáticamente al perfil guardado al vencer el tiempo de audio, con una transición suave. Aplicar guarda la curva. Si Windows no ofrece acceso temporal, se conserva la edición gráfica.
- **Solo** aísla la banda seleccionada durante cinco segundos en la misma ruta temporal. Usa un paso de banda para campanas y paso bajo o alto para estantes. Mantiene el preamplificador y añade 12 dB de atenuación. Pulsa **Volver** para terminar antes. Cambiar el perfil invalida la prueba.
- **Audio → Espacio para audífonos** permite elegir Apagado, Estudio, Amplio o Sala con el APO propio en estéreo. Estudio mezcla parte de cada canal en el oído contrario con un retardo corto. Amplio y Sala añaden reflexiones. La mezcla arranca apagada y se conserva con la curva de la salida en CAPX. Se suspende al usar bypass o una ruta incompatible. El limitador sigue protegiendo ambos canales después del efecto.
- El espacio parte de una señal estéreo. La entrada discreta 5.1 sigue pendiente. Los perfiles anteriores se leen sin activar el efecto. Actualiza el APO y Studio juntos para usar los perfiles con espacio.

Consulta [guía portátil](native/windows/PORTABLE.txt), [hitos Windows](ROADMAP.md) y [puertas del APO](native/windows/APO-ROADMAP.md). No se publicará un instalador como versión comercial ni se ofrecerá soporte externo. macOS nativo queda fuera de esta etapa.

### Dinámica

En **Audio → Modo nocturno** puedes atenuar las bandas fuertes con tres intensidades. El ajuste usa las bandas dinámicas 13 a 16 y se conserva con el perfil. Si alguna está personalizada, se respeta y se bloquea el ajuste automático.
