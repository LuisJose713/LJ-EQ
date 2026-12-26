# LJ-EQ Studio

**Proyecto de uso personal.** LJ-EQ se desarrolla para el entorno de audio, los equipos y las necesidades de su propietario. No tiene como objetivo convertirse en un producto comercial, ofrecer soporte a terceros ni mantener un canal de distribución pública. Las compilaciones e instaladores se consideran artefactos personales de prueba/uso.

Ecualizador paramétrico nativo C++20 para Windows x64. De 12 a 31 bandas en el editor principal, DSP de doble precisión y perfiles locales.

**Antes de escuchar**, baja el volumen. Los presets nuevos calculan el preamplificador con la respuesta conjunta de los filtros. Algunas curvas de 31 bandas pueden sonar bastante más fuertes. Abrir un perfil guardado conserva sus valores.

Puedes usar el mismo paquete en tus PC propios, sin activación. Cada equipo guarda sus ajustes en `%LOCALAPPDATA%\LJ-EQ`. En instalaciones nuevas, las consultas de actualización son manuales. Si quieres que Studio se abra al iniciar sesión, activa **Configuración → Iniciar con Windows · minimizado**. Con CABLE como salida predeterminada, Studio debe permanecer activo para oír la música.

Los botones de las esquinas superiores permiten ocultar y recuperar la barra izquierda (**F9**) y el panel de banda derecho (**F8**) por separado. La curva y los faders aprovechan el espacio libre. También puedes elegir los paneles en **Configuración → Personalizar espacio de trabajo**. LJ-EQ recuerda ambas elecciones al reiniciar y al guardar tu espacio. **F11** controla por separado la vista de solo curva al reducir la ventana.

El selector ofrece **12, 16, 18, 24, 28 y 31 bandas**. Las sesiones nuevas empiezan con 12. Si abres un perfil con otra cantidad, el editor conserva sus filtros y muestra ese valor mientras siga en uso. Al ampliar una curva con ajustes de ganancia, los filtros añadidos empiezan a 0 dB. Al reducirla se retiran los últimos filtros y puedes recuperar la curva anterior con Deshacer. Con la curva plana, 31 bandas distribuyen los controles de 20 Hz a 20 kHz en tercios de octava. La vista de faders usa dos filas cuando hace falta.

La EQ dinámica y el espacio Hi-Fi multicanal mantienen 16 bandas. La ABI 3 amplía el tamaño de los ajustes. Actualiza el ejecutable y la DLL juntos.

La [definición de uso personal](docs/PERSONAL-USE.md) fija las prioridades y los límites del proyecto. La [auditoría de Windows](docs/AUDITORIA-WINDOWS.md) detalla las funciones verificadas, el estado de cada ruta y las pruebas pendientes en hardware. Consulta la [guía de rutas, bandas y pruebas de audio](docs/REVISION-AUDIO.md) para interpretar el estado de Windows, comparar los perfiles y reproducir la medición de 252 tonos. Las ediciones de [macOS](https://github.com/LuisJose713/LJ-EQ/tree/development/macos-native/native/macos) e [iOS](https://github.com/LuisJose713/LJ-EQ/tree/feature/ios-studio-mvp/ios) se desarrollan en ramas independientes.

## Versiones

- **Código actual:** 0.6.5 (consulta [native/VERSION](native/VERSION)). Candidato de desarrollo.
- **Descarga pública anterior:** [Studio 0.6.0 ZIP](downloads/windows/LJ-EQ-Studio-0.6.0-x64.zip). Se conserva como archivo histórico; no representa una promesa de soporte ni un canal de publicación activa.

## Construir en Windows

Antes de reinstalar, guarda una copia de `%LOCALAPPDATA%\LJ-EQ` y del paquete anterior. Usa **Archivo → Salir de LJ-EQ**. Cerrar la ventana puede dejar el proceso en la bandeja. El instalador exige una carpeta vacía para la primera instalación y confirmación para reemplazar los archivos de una instalación registrada. Las instalaciones silenciosas de reemplazo se rechazan.

Abre Developer PowerShell de Visual Studio con CMake y SDK de Windows. El script detecta NSIS y lo reutiliza; si falta, instala el paquete `NSIS.NSIS` mediante WinGet (Microsoft App Installer) y localiza `makensis.exe` sin reiniciar la consola. La primera instalación puede necesitar Internet y autorización UAC. NSIS solo se usa para construir el Setup, no para ejecutar Studio:

```powershell
.\Crear-native-installer.cmd
```

El script compila Studio, ejecuta las pruebas, genera el instalador local sin firma `LJ-EQ-Studio-0.6.5-x64-Setup-UNSIGNED.exe` en `native-packages` y lo abre automáticamente con UAC solo si todas las etapas terminan correctamente. Antes de actualizar, usa **Archivo → Salir de LJ-EQ** para cerrar el proceso. Para generar el instalador sin abrirlo, usa `.\Crear-native-installer.cmd --build-only`. La instalación predeterminada usa `C:\Program Files\LJ-EQ Studio`. Conserva una copia de tus perfiles antes de probar una actualización.

El instalador personal detecta las dependencias de audio. Si falta **VB-CABLE estándar**, ofrece descargar el paquete original de [VB-Audio](https://www.vb-cable.com/) para usar el DSP de LJ-EQ. VB-CABLE es donationware y las contribuciones son bienvenidas. Consulta las [condiciones del proveedor](https://vb-audio.com/Services/licensing.htm). Con tu aceptación, Setup verifica el SHA-256 del ZIP y del ejecutable x64, comprueba Authenticode, ejecuta el instalador oficial y comprueba el registro del servicio. No incluye los cables A+B ni C+D.

Reinicia Windows después de instalar el controlador. Con **CABLE Input** como salida predeterminada de Windows, Studio detecta **CABLE Output** del mismo adaptador e inicia la reproducción al abrirse, incluso minimizado. Mantén desactivado **Escuchar este dispositivo** en CABLE Output para evitar una segunda ruta. Studio prioriza Bluetooth, audífonos, otras salidas USB y altavoces compatibles. Al desconectar un dispositivo, la música puede pasar a los parlantes. El nombre de la salida y el volumen de CABLE Input aparecen en la barra inferior.

**Consultar el audio sin interrumpirlo.** Mientras Studio envía el sonido de VB-CABLE a una salida física, pulsa **Audio** en la barra lateral para consultar el dispositivo y el estado del motor. El porcentaje junto al nombre corresponde a CABLE Input. **Preamp** ajusta la ganancia previa del ecualizador en dB. Para interrumpir el envío usa **Detener audio** en la barra inferior.

**Cerrar la ventana y seguir escuchando.** En uso normal, la **X** y **Alt+F4** dejan Studio en segundo plano. Para abrirlo otra vez, pulsa el icono junto al reloj o ejecuta el acceso directo. Si la bandeja no está disponible, la ventana queda minimizada en la barra de tareas.

**Salir por completo.** Usa **Archivo → Salir de LJ-EQ** o el menú del icono. Si Windows usa CABLE Input, Studio intenta pasar la reproducción predeterminada a la salida física antes de detener el motor. Conserva el silencio y puede bajar el volumen físico al nivel de CABLE Input. Si Windows rechaza el cambio durante la reproducción, Studio sigue activo y avisa. Al abrirlo otra vez, si sigue seleccionada esa salida, intenta retomar CABLE Input después de arrancar el motor. El cambio usa una interfaz de Windows no documentada y puede causar una pausa breve. Los reproductores fijados a un dispositivo concreto podrían seguir en CABLE Input.

Para reanudar después de detener la ruta, elige **Audio → Ruta de audio → Usar salida automática**. Si eliges una salida física directamente en Windows, Studio sigue esa salida. Los cambios automáticos entre audífonos y parlantes durante la reproducción mantienen CABLE Input como predeterminado.

Equalizer APO sigue disponible como respaldo opcional. Si falta, Setup ofrece su instalador oficial con verificación SHA-256. Una instalación silenciosa de Studio no inicia instaladores de terceros. No se fuerza un reinicio ni se registra el APO experimental. Si falla una descarga, vuelve a ejecutar Setup para reintentar. Desinstalar Studio no elimina los controladores compartidos.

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

En un equipo que ya tenga el componente APO propio provisionado y una salida
sin otros efectos detectados, abre **Audio > Motor nativo · Estado**. Si el
preflight de la salida actual devuelve candidato de laboratorio, se habilita
**Probar nativo**. Con consentimiento explícito, Studio neutraliza su perfil
externo y comprueba el resultado antes de conectar el trabajador CAPX a esa salida. La opción `--native-apo-lab` aplica la misma comprobación. Si la configuración es ilegible o el archivo vinculado no pertenece a Studio, se cancela la prueba. Se vuelve a verificar
identidad, formato y efectos en cada escritura. No se instala, registra ni
desinstala ningún APO. El estado «perfil guardado» no certifica audición.

Usa Studio y el APO de la misma compilación para probar la curva y las 16
bandas dinámicas en una sola actualización. Al volver a un perfil sin
dinámica, Studio limpia las bandas anteriores. La protección de picos se
configura por separado al abrir el flujo. Usa volumen bajo y, antes de
cerrar, desactiva la dinámica y activa Bypass en cada canal. Vuelve a abrir
Studio para regresar al modo normal. Un cambio de dispositivo, formato o efecto termina
la autorización de esa sesión. Si no hay candidato, solo se ofrece actualizar
el diagnóstico. La instalación estándar sigue usando Equalizer APO; faltan
paquetes de extensión compatibles, firma de producción y validación física
antes de la activación automática del motor propio.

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

`Preparar-actualizacion.ps1 -Novedades "Descripción"` prepara solo un candidato local y sus hashes; el canal público permanece reservado a la publicación verificada.

## Retención de picos en Windows

Con el espectro visible y la vista de fase desactivada, abre **Configuración → Retener picos del espectro · 1,5 s**. La línea ámbar conserva el máximo de cada frecuencia mostrada durante 1,5 segundos de audio y luego desciende a 12 dB por segundo. La línea azul sigue la señal en vivo. Los máximos se calculan sobre los cuadros mostrados, por lo que un transitorio entre dos cuadros puede pasar inadvertido.

En la ventana completa, elige **Configuración → Congelar espectro**. Si hay señal suficiente y la captura está completa, el indicador FFT bajo la gráfica muestra la frecuencia del máximo entre 20 Hz y 20 kHz y su nivel en dBFS. Haz clic en **→ Banda** para seleccionar el filtro activo más cercano en la escala logarítmica. La selección conserva la ganancia y la frecuencia. La precisión depende de la resolución de la FFT. Un pico forma parte de la música y por sí solo no indica que haya que corregirlo.

La opción de retener picos se inicia desactivada en cada sesión. **Congelar espectro** detiene las dos líneas. Al reanudar o cambiar de salida se empieza una medición nueva. Estos controles solo afectan al gráfico.

## Audio y límites

- En la salida automática, WASAPI mide la mezcla compartida. Para aplicar los filtros externos, Equalizer APO debe estar instalado, vinculado y activo en la salida física elegida. Guardar el perfil por sí solo no confirma el efecto audible. Las aplicaciones deben usar la mezcla compartida.
- Hi-Fi permite editar perfiles de distribución de altavoces 2.0, 2.1, 2.2, 4.0, 4.1 y 4.2. La asignación a salidas físicas está pendiente.
- Con VB-CABLE, el DSP de LJ-EQ procesa el perfil y envía la mezcla a la salida física elegida. En estéreo admite EQ enlazado, L/R y Mid/Side. La EQ dinámica tiene 16 bandas globales y el limitador de picos de muestra actúa a −1 dBFS. Consulta las [pruebas y límites](docs/REVISION-AUDIO.md).
- APO propio: banco COM/CAPX probado en laboratorio. Sin paquete firmado, extensión OEM verificada ni aceptación física, no se activa ni sustituye el motor existente.
- Dynamic EQ y protección avanzada no deben confundirse con efectos activos en la ruta externa.

Consulta [guía portátil](native/windows/PORTABLE.txt), [hitos Windows](ROADMAP.md) y [puertas del APO](native/windows/APO-ROADMAP.md). No se publicará un instalador como versión comercial ni se ofrecerá soporte externo. macOS nativo queda fuera de esta etapa.

### Espacio para audífonos en Windows

Con la ruta de VB-CABLE activa y una salida estéreo, abre **Audio → Espacio para audífonos**. Usa **Música** como punto de partida para voces y **Cine** para una escena más amplia. Los tres controles admiten ajustes independientes durante la escucha.

- **Frente** mezcla una señal filtrada y ligeramente retrasada del canal opuesto para suavizar la separación entre ambos oídos.
- **Traseros** usa la diferencia entre izquierda y derecha cuando la fuente es estéreo. Con una entrada 5.1, emplea directamente el par trasero o lateral y muestra el nombre correspondiente.
- **Ambiente** añade tres reflexiones tempranas. La salida sigue siendo estéreo.

Para usar **5.1 → estéreo**, Windows debe ofrecer en CABLE Output seis canales PCM con la distribución trasera o lateral declarada. La salida física debe tener dos canales a la misma frecuencia. Comprueba la indicación 5.1 en **Audio → Ruta de audio**. El formato indica la capacidad de la entrada, no garantiza que la aplicación envíe sonido por los seis canales. Studio mezcla el centro y el canal de bajas frecuencias en ambos oídos. Los retardos y filtros de oído opuesto se ajustan con Frente y Traseros o Laterales. La mezcla a dos canales se conserva incluso al desactivar los efectos. El programa no cambia el formato de los dispositivos.

**Sin efecto** lleva los tres controles a cero. **Cancelar** recupera la mezcla anterior. **Aplicar** conserva el ajuste hasta detener la ruta. El bypass del perfil suspende el procesamiento espacial. La mezcla reserva margen para los retardos, de modo que el nivel puede bajar al subir la intensidad. Los cambios se suavizan en un máximo de 20 ms antes de la EQ y del limitador.

En **Audio → Modo nocturno** puedes atenuar las bandas fuertes con tres intensidades. El ajuste usa las bandas dinámicas 13 a 16 y se conserva con el perfil. Si alguna está personalizada, se respeta y se bloquea el ajuste automático. La ruta externa de Equalizer APO no ejecuta estos dos efectos.
