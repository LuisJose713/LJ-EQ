# LJ-EQ Studio 0.6.6 — aceptación de Reliability

La versión de archivo sigue siendo 0.6.5 durante el desarrollo. El tag
`v0.6.5-stable.1` es la referencia estable y no debe modificarse.
La validación automática del commit `9e57f981b0cf5def1b4a9da6c13a278769ff6075eec29f7c7d38874b6e420d57` terminó correctamente
(run [49960169150](https://github.com/LuisJose713/LJ-EQ/actions/runs/49960169150)).
El propietario informó que las mejoras anteriores, incluida la barra inferior,
funcionaban en su PC. El CI posterior de cambios rápidos también aprobó
([49961244907](https://github.com/LuisJose713/LJ-EQ/actions/runs/49961244907)).

### Evidencia local — 2026-12-16

El propietario compartió el resultado de Developer PowerShell:

- CTest: **97/97 aprobadas**, 0 fallos, 49.03 segundos.
- CPack/NSIS: generado `LJ-EQ-Studio-0.6.5-x64-Setup-UNSIGNED.exe`.
- Instalador: «Instalador finalizado correctamente».

Esto documenta compilación/pruebas locales, generación del paquete e instalación
con salida exitosa. No se proporcionaron el SHA local exacto ni el hash del
Setup. Después de esta instalación, el propietario confirmó «fisicamente todo bien».
Se registra como aprobación funcional general del candidato instalado. No se
aportaron resultados individuales por dispositivo, duración exacta de la
escucha, muestras de CPU/RAM ni evidencia específica de reparación/regreso
a la estable. No se ha publicado el instalador ni cambiado la versión.

## 1. Preparación y actualización

- Usa la orden explícita de salir de Studio (no X ni Alt+F4, que cierran
  a la bandeja). Si el traspaso de audio falla, no fuerces el cierre ni
  continúes con la instalación. Confirma que el proceso terminó y que
  Windows reproduce directamente por la salida física esperada.
  Conserva una copia completa de
  `%LOCALAPPDATA%\LJ-EQ\Profiles` fuera de esa carpeta.
- Conserva por separado el Setup estable que ya probaste. El candidato
  todavía usa el mismo nombre de archivo 0.6.5 y el script lo reemplaza.
  Si no tienes ese Setup, compila el tag estable en un directorio de trabajo
  independiente antes de actualizar. No muevas ni elimines el tag.
- Desde Developer PowerShell, en la raíz del repositorio:

```powershell
git pull --ff-only origin main
git rev-parse HEAD
.\Crear-native-installer.cmd --build-only
if ($LASTEXITCODE -ne 0) { throw 'No instalar: compilación o pruebas fallidas' }
$setup = Get-Item -LiteralPath '.\native-packages\LJ-EQ-Studio-0.6.5-x64-Setup-UNSIGNED.exe'
Get-FileHash -LiteralPath $setup.FullName -Algorithm SHA256
```

Anota el commit y el hash del Setup. Solo tras una compilación exitosa,
abre el Setup recién generado con UAC. No uses un ejecutable anterior si
falla el build. El instalador no está firmado. No reinstales Equalizer APO
si el motor existente funciona.

Comprueba que se abre Studio, los perfiles y la sesión siguen disponibles,
hay una sola entrada de Studio en Aplicaciones instaladas y el audio se
escucha. No es necesario registrar ningún APO experimental.

## 2. Perfiles automáticos: prueba física

Usa dos salidas físicas ya habilitadas en Equalizer APO. Reduce el volumen
físico antes de cambiar de dispositivo. Para distinguir perfiles usa
atenuaciones moderadas, no realces extremos.

| Caso | Resultado esperado |
|---|---|
| Opción desactivada | Comportamiento anterior, sin cargar curvas guardadas automáticamente |
| Guardar perfiles A y B desde Archivo | Cada salida conserva su archivo independiente |
| Activar opción en Audio | La curva de la salida actual no cambia si ya está identificada |
| A → B y B → A | Se selecciona el perfil correspondiente tras estabilizar la salida |
| A → B → A rápidamente | No se recarga una curva de un dispositivo transitorio |
| Salida sin perfil | Se conserva la curva actual |
| Edición durante el cambio | Se prioriza el ajuste explícito, sin reemplazo automático durante el gesto |
| Mismo dispositivo, reconexión o metadatos transitorios | No se reaplica automáticamente una curva sobre ediciones por pérdida temporal de identidad |
| Desactivar y reiniciar | La opción permanece desactivada |
| Minimizar y restaurar | El control de audio continúa; los indicadores vuelven al restaurar |

Comprueba la respuesta audible a volumen bajo, no solo la curva dibujada.
Copia el diagnóstico del motor después de cada cambio relevante: incluye
`Automatic device profiles`, `Automatic device selection` y el estado de
escritura externa. Un perfil almacenado no demuestra por sí solo audición.
No dañes perfiles reales para simular archivos corruptos: existen pruebas
automatizadas con archivos temporales para ese caso.

## 3. Continuidad y recursos

Realiza al menos 30 minutos de escucha normal, incluyendo cambios de salida,
edición, minimizar/restaurar y suspensión/reanudación. Anota cualquier
interrupción, latencia perceptible, saturación o pérdida de ajustes.
Los 30 minutos de PCM sintético de CI no reemplazan esta prueba.

Toma dos diagnósticos en reposo y dos durante escucha/minimización, con
intervalos de tiempo anotados. El uso medio del proceso Studio en
equivalentes de un núcleo se calcula con
`100 × (delta CPU user ms + delta CPU kernel ms) / delta monotonic ms`.
Puede superar 100% si usa más de un núcleo. No confundir esa métrica con
CPU total del sistema. Working set, pico y private commit son métricas del
proceso Studio; no incluyen el proceso de audio de Windows ni el APO externo.
No establecer límites de aceptación sin mediciones reales comparables.

### Cierre, bandeja y recuperación de salida

Con volumen físico moderado y una pista continua, registra la salida de
Windows, la salida física y el estado del puente antes y después de cada caso.

| Caso | Criterio de aceptación |
|---|---|
| X y Alt+F4 | Studio permanece activo en la bandeja; el audio y la curva siguen funcionando |
| Reabrir desde bandeja o acceso directo | Se recupera la ventana sin duplicar el proceso ni interrumpir la escucha |
| Desconectar salida activa con Studio oculto | Se recupera una salida disponible; anotar tiempo de recuperación y cualquier silencio |
| Salida explícita con VB-CABLE activo | Windows recupera la reproducción directa antes de detener el puente; no hay aumento inesperado de volumen |
| Traspaso rechazado | El puente permanece activo; no forzar la terminación para completar la prueba |
| Reiniciar Studio | Se recupera el puente solo si corresponde al par guardado y la reproducción está operativa |

La salida completa no exige que la ecualización del puente siga activa;
exige que el audio de Windows siga disponible. Registra por separado el
estado de la ruta externa y cualquier pérdida de ecualización.

### Comparación visible/minimizado/bandeja sin muestreador permanente

Usa el mismo dispositivo, pista o lista, curva, volumen, alimentación y plan
de energía en los tres estados. Desactiva la selección automática si no
forma parte de la prueba. Espera un minuto tras cada cambio de visibilidad.

Para cada intervalo de cinco minutos, toma el diagnóstico al inicio y al
final. Para el intervalo minimizado, toma la primera muestra inmediatamente
antes de minimizar y la segunda inmediatamente después de restaurar;
anota ambos tiempos de transición. Para bandeja, usa X después de la primera muestra y reabre solo al final.
No abras Studio durante el intervalo oculto.
Estas muestras incluyen el coste de las transiciones y no son una medición
pura del estado minimizado. Repite tres veces, alternando el orden.

| Estado / repetición | Delta monotónico (ms) | Delta CPU usuario + kernel (ms) | CPU equivalente a un núcleo (%) | Working set inicio/fin | Private commit inicio/fin | Incidencias audibles |
|---|---|---|---|---|---|---|
| Visible | | | | | | |
| Minimizado | | | | | | |
| Bandeja | | | | | | |

Descarta y repite un intervalo si Studio se reinicia, el delta monotónico
no es positivo o un contador acumulativo disminuye. Compara la mediana
de CPU de los tres intervalos por estado; conserva también las muestras
individuales. No interpretes el pico acumulado de working set como pico
del intervalo. Para investigar crecimiento de memoria, conserva muestras
de private commit durante la prueba prolongada de 30 minutos.

Registra si el equipo estaba conectado a CA o batería. El porcentaje de
batería y los tiempos de CPU no miden vatios ni julios del proceso; deja
energía como no medida si no dispones de instrumentación comparable.
No cambies el plan de energía ni instales herramientas para esta prueba.

## 4. Reparación y regreso a la estable

Si una actualización falla, conserva diagnósticos y los perfiles actuales
en otra copia. Sal explícitamente de Studio y verifica el traspaso de audio
como en la sección 1. Si falla, detén el procedimiento. Reinstala el Setup estable conservado y
verifica la escucha antes de restaurar archivos. No borres el directorio de
perfiles ni sustituyas configuraciones de Equalizer APO de forma automática.
La restauración de perfiles es una operación explícita con Studio cerrado;
usa solo una copia conocida y conserva las dos versiones de los datos.
Comprueba el registro de Aplicaciones instaladas, inicio, perfiles y audio.

La desinstalación y la reparación deben probarse en un entorno de prueba
o en el PC del propietario con respaldo previo. No desinstales un motor
externo funcional para validar Studio.

## 5. Cierre

Registrar SHA, hash del Setup, Windows, dos dispositivos probados, resultado
de cada caso y mediciones de recursos. Marcar como pendiente todo lo no
probado. No aumentar la versión ni publicar instalador hasta que se hayan
confirmado los resultados físicos relevantes y las pruebas del SHA final.
