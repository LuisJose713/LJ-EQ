# LJ-EQ Studio

Ecualizador paramétrico nativo C++20 para Windows x64. Hasta 16 bandas, DSP de doble precisión y perfiles locales.

Consulta la [guía de rutas, bandas y pruebas de audio](docs/REVISION-AUDIO.md) para interpretar el estado de Windows, comparar los perfiles y reproducir la medición de 252 tonos. Las ediciones de [macOS](https://github.com/LuisJose713/LJ-EQ/tree/development/macos-native/native/macos) e [iOS](https://github.com/LuisJose713/LJ-EQ/tree/feature/ios-studio-mvp/ios) se desarrollan en ramas independientes.

## Versiones

- **Código actual:** 0.6.5 (consulta [native/VERSION](native/VERSION)). Candidato de desarrollo.
- **Descarga pública anterior:** [Studio 0.6.0 ZIP](downloads/windows/LJ-EQ-Studio-0.6.0-x64.zip). El canal de actualización conserva esa versión hasta publicar un paquete revisado y firmado.

## Construir en Windows

Abre Developer PowerShell de Visual Studio con CMake, SDK de Windows y NSIS instalados:

```powershell
.\Crear-native-installer.cmd
```

Ejecuta compilación y pruebas antes de generar el instalador **UNSIGNED-QA** en `native-packages`. La compilación local de Studio usa el SDK de Windows, no requiere WDK ni Inf2Cat y desactiva explícitamente el APO experimental y sus pruebas de instalación. El diagnóstico de solo lectura sigue disponible. La integración de Equalizer APO externo permanece activa. No descarga el motor al compilar: la descarga opcional se realiza al ejecutar el instalador interactivo. GitHub valida código; el propietario genera el EXE localmente. Cierra Studio antes de actualizar. Conserva tus perfiles y comprueba instalación, desinstalación y audio en un equipo real.

El instalador interactivo detecta Equalizer APO y, si falta, ofrece descargar la versión oficial x64 1.4.2, verifica SHA-256 y abre su instalador original para elegir los dispositivos. No reinstala una copia detectada; el modo silencioso no descarga ni cambia audio. Si se omite o falla la descarga, Studio sigue instalado y permite configurar el motor desde Audio. La desinstalación de Studio no elimina Equalizer APO ni sus perfiles. Se usa RemoteSigned solo en el proceso del asistente de instalación, respetando las políticas de grupo.

Para un ZIP portátil, ejecuta `.\Validar-native-windows.cmd`. Extrae todo y abre `ljeq_editor_preview.exe` junto a `ljeq_native.dll`.

## APO propio: validación local independiente

En Developer PowerShell de Visual Studio ejecuta:

```powershell
.\Validar-apo-propio.ps1
```

Compila el DLL propio x64 con el SDK, ejecuta las pruebas COM, CAPX y PCM con memoria DSP bloqueada en el host de laboratorio, e informa el SHA-256. No crea el EXE de Studio ni modifica dispositivos. Para validar el INF con tu WDK instalado, añade `-InfVerif 'ruta\infverif.exe' -ValidateInfOnly`; para generar también el catálogo de laboratorio, añade `-InfVerif 'ruta\infverif.exe' -Inf2Cat 'ruta\inf2cat.exe'`. Solo se ejecutan herramientas con firma Microsoft válida. El resultado es un componente de laboratorio, no un controlador firmado o instalable en la salida física. La integración OEM y la autorización de firma/activación se verifican por separado.

## Diagnóstico del controlador físico

Con los audífonos seleccionados en Windows, ejecuta `.\Diagnosticar-native-audio.ps1` después de compilar el candidato. Lee el dispositivo, el formato, los efectos y la identidad del INF OEM sin modificar el sistema. El informe permite preparar la extensión específica, pero no autoriza instalarla.

`Preparar-actualizacion.ps1 -Novedades "Descripción"` prepara solo un candidato local y sus hashes; el canal público permanece reservado a la publicación verificada.

## Audio y límites

- Salida automática: WASAPI mide la mezcla compartida; Equalizer APO aplica los filtros mientras el motor propio no esté certificado. Selecciona la salida física y activa las mejoras de Windows. TIDAL debe usar modo compartido.
- Con VB-CABLE, el DSP de LJ-EQ procesa el perfil y envía la mezcla a la salida física elegida. En estéreo admite EQ enlazado, L/R y Mid/Side. La EQ dinámica tiene 16 bandas globales y el limitador de picos de muestra actúa a −1 dBFS. Consulta las [pruebas y límites](docs/REVISION-AUDIO.md).
- APO propio: banco COM/CAPX probado en laboratorio. Sin paquete firmado, extensión OEM verificada ni aceptación física, no se activa ni sustituye el motor existente.
- Dynamic EQ y protección avanzada no deben confundirse con efectos activos en la ruta externa.

Consulta [guía portátil](native/windows/PORTABLE.txt), [hitos Windows](ROADMAP.md) y [puertas del APO](native/windows/APO-ROADMAP.md). El canal público solo cambia con la publicación verificada; no subas un instalador QA como versión final. macOS nativo queda fuera de esta etapa.
