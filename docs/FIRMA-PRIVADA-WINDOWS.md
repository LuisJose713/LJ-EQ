# Firma privada de LJ-EQ Studio (Windows)

Uso exclusivamente personal. No requiere comprar un certificado comercial. Ejecutar en Developer PowerShell de Visual Studio, con el SDK de Windows instalado, bajo la cuenta habitual que compila LJ-EQ.

1. ` .\Firmar-actualizacion-privada.ps1 -Initialize -TrustCertificate ` (sin espacios iniciales). Revisar la huella SHA-256 mostrada y escribir CONFIAR únicamente para el certificado recién creado.
2. ` .\Firmar-actualizacion-privada.ps1 -Build ` para compilar, ejecutar CTest, empaquetar, firmar una copia del EXE y verificar Authenticode y el pin del editor. Opcionalmente agregar `-TimestampUrl` con un servicio RFC 3161 HTTPS compatible. Sin sello de tiempo, el certificado debe seguir vigente al verificar; no se acepta esa excepción en el flujo público.
3. El instalador firmado queda fuera del repositorio, en `%LOCALAPPDATA%\LJEQ-PrivateSigning\releases\<version>`. Verificar instalación y actualización en el equipo real antes de distribuir. No se publica nada automáticamente.

La clave RSA se crea no exportable en Cert:\CurrentUser\My. El certificado público y su huella se conservan localmente. La confianza explícita se agrega únicamente al usuario actual; no se modifica la confianza de toda la máquina, UAC, SmartScreen, Secure Boot ni la firma del APO. La confianza local no equivale a reputación pública y no garantiza que desaparezcan avisos de Windows. No compartir PFX, claves privadas ni archivos secretos. Si se pierde el equipo o caduca la clave, se necesita una nueva identidad y una migración de confianza manual; no rotar automáticamente. Revocar la confianza eliminando el certificado exacto de Root y TrustedPublisher si deja de usarse.

El actualizador integrado todavía debe validar el pin confiable, la firma, la versión y el hash antes de ejecutar un instalador. Este flujo prepara la identidad y artefactos, no implementa descargas o ejecución automática. El certificado local no autoriza firma de controladores de Windows. No publicar en el canal público por ahora.
