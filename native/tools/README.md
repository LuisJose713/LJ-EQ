# Auditoría local de memoria y concurrencia

Desde Linux con CMake y Clang:

```bash
bash native/tools/audit-memory.sh /tmp/ljeq-asan
LJEQ_SANITIZER=thread bash native/tools/audit-memory.sh /tmp/ljeq-tsan
```

Usar carpetas separadas para ASan/UBSan y TSan. La primera ejecución busca accesos inválidos, comportamiento indefinido y fugas; la segunda busca carreras de datos. Los sanitizadores instrumentan ocho pruebas del núcleo portable, incluida la creación y destrucción repetida del analizador. No prueban COM, WASAPI físico, instalación de drivers ni interfaz Windows. No son benchmarks de latencia. No se restaura ningún workflow archivado.

No declarar ausencia de fugas o carreras hasta ejecutar y revisar los resultados. Para comparar CPU, memoria y p99 de audio utilizar compilaciones Release sin instrumentación, en el mismo equipo, con igual carga y dispositivo.
