# LJ-EQ Studio — alcance de uso personal

## Propósito

LJ-EQ es un proyecto de software personal, desarrollado para el uso directo de su propietario en sus propios equipos y sistemas de audio. No es un producto comercial ni tiene como objetivo vender licencias, ofrecer soporte a terceros, recopilar usuarios o mantener una distribución pública.

La prioridad es conseguir una herramienta de audio fiable, precisa, cómoda y mantenible para el uso cotidiano. No se añadirán funciones solo para ampliar el catálogo o aparentar un producto comercial.

## Prioridades

1. **Estabilidad y seguridad:** evitar bloqueos, cortes, doble procesamiento, cambios inesperados de dispositivo y pérdida de perfiles.
2. **Calidad de audio:** DSP preciso, niveles controlados, bypass fiable, ausencia de clipping no deseado y mediciones coherentes.
3. **Compatibilidad personal:** validar primero los equipos, audífonos, parlantes, interfaces y aplicaciones que realmente utiliza el propietario.
4. **Rendimiento:** bajo consumo en reposo, respuesta fluida al editar bandas y liberación correcta de recursos al minimizar o cerrar.
5. **Interfaz:** diseño profesional, legible y consistente entre ventanas, escalas HiDPI y plataformas; sin rediseños que comprometan funciones estables.
6. **Configuración local:** perfiles y preferencias guardados en el equipo, con recuperación segura y copias antes de cambios importantes.
7. **Mantenimiento sencillo:** compilación local, instaladores de uso propio y actualizaciones controladas, reversibles y verificadas.

## Funciones dentro del alcance

- Ecualizador paramétrico de 16 bandas, presets musicales y de equipos, preamp, bypass, espectro y protección de picos.
- Audio habitual del sistema con selección segura de salida; evitar dependencias de cables virtuales obligatorios cuando la ruta nativa validada lo permita.
- Perfiles personales locales y recuperación de la última configuración válida.
- Sección Hi-Fi independiente y opcional para configuraciones 2.0, 2.1, 2.2, 4.0, 4.1 y 4.2, únicamente cuando las salidas físicas y el mapeo estén comprobados.
- Controles avanzados ocultos por defecto para mantener la pantalla principal limpia.
- Soporte Windows y macOS solo cuando cada implementación pueda compilarse y validarse de forma nativa.

## Criterios técnicos y de aceptación

- No afirmar que una ruta procesa audio solo porque un perfil se guardó o un medidor se mueve; comprobar la señal audible en la salida real.
- No activar ni instalar automáticamente el APO propio experimental. Requiere firma, integración compatible, recuperación segura y pruebas físicas antes de cualquier activación normal.
- No declarar multicanal funcional en hardware hasta comprobar asignación de canales, niveles, latencia y comportamiento de cada salida física.
- Probar cambios de dispositivo, desconexiones, cierre, restauración de perfiles, bypass, sesiones prolongadas y escalado de interfaz.
- Medir CPU, memoria, latencia y pérdidas de audio en reposo y bajo carga; conservar resultados reproducibles.
- Mantener un camino de recuperación y una copia de perfiles antes de una actualización.
- El propietario compila y valida los instaladores en sus propios equipos. Un build correcto no sustituye la prueba de hardware.

## Fuera de alcance

- Venta, licencias comerciales, suscripciones, telemetría de uso, cuentas de usuario, analítica de audio y soporte a terceros.
- Infraestructura de distribución pública, publicación automática de versiones o certificaciones comerciales que no sean necesarias para ejecutar el programa de forma segura en los equipos del propietario.
- IA, recomendaciones automáticas, calibración por micrófono, grabación, nuevos modos DJ, convolución FIR o arquitectura de plugins, salvo que el propietario identifique una necesidad concreta.
- Reescrituras amplias o cambios de motor sin una mejora demostrable y pruebas de regresión.

## Regla de cambios

No eliminar funciones existentes que ya funcionen. No modificar el motor de audio, las rutas de señal ni el formato de perfiles como parte de una limpieza documental. Todo cambio técnico futuro debe ser pequeño, revisable, reversible y validado antes de integrarse en `main`.

El repositorio puede conservar documentación y código histórico; eso no convierte el proyecto en una oferta comercial ni implica soporte o mantenimiento para terceros.
