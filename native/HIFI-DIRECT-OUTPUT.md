# Salida Hi-Fi directa: infraestructura experimental

Se añade una ruta de bytes PCM enteros (16, 24, 32 bits, incluidos contenedores con bits válidos inferiores) sin convertir a Float32. El adaptador Windows negocia exclusivamente el formato exacto, rechaza dispositivos no confirmados, no cambia la salida predeterminada y no vuelve automáticamente a mezcla compartida. No se activa por defecto ni se conecta a VB-CABLE. Pruebas sintéticas de formato y copia; ninguna apertura del DAC en CI.

El reproductor futuro deberá entregar PCM decodificado con su formato original, preparar paquetes completos fuera del hilo de audio, manejar fin de pista y drenaje, cambiar de tasa mediante reapertura explícita, integrar cancelación y ofrecer una elección visible entre paso directo y DSP. Este adaptador por sí solo no reproduce TIDAL, FLAC o MQA, no intercepta audio exclusivo de otras aplicaciones y no certifica bit-perfect físico ni MQA.

Para MQA codificado, solo el transporte directo de bytes evita modificar los bits de señalización dentro de LJ-EQ; el reproductor, el dispositivo y la ruta completa deben ser compatibles. Para FLAC con EQ, aplicar el DSP al PCM decodificado y conservar tasa/precisión hasta la salida; no llamar bit-perfect a ese modo.

Referencias de implementación: Microsoft IAudioClient::Initialize, IsFormatSupported, Exclusive-Mode Streams. El protocolo de eventos exclusivos exige paquetes de tamaño completo y período igual a duración. Se solicita formato exacto sin conversión y se reintenta una vez con alineación de búfer si Windows lo exige. No se declara compatibilidad física hasta probar con DAC real.
