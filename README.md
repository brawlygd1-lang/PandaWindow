# PandaPulse 1.1 · Lukas

Geode 6.1.0 / Geometry Dash 2.2091 · Android ARM64 y Windows x64

## Galaxy Fit3 y otros sensores Bluetooth

1. Extrae el ZIP de tu plataforma e instala el archivo .geode desde Geode. Sustituye la versión 1.0 si la tenías instalada. Instala PandaLink.apk en el Android que se conectará al sensor. Es una compilación de prueba firmada con una clave de depuración. En futuras actualizaciones de la APK podría ser necesario desinstalar la anterior.
2. Ponte la Fit3, mantén el vínculo con el teléfono y activa Ajustes → Samsung Health → Frecuencia cardíaca → Medir continuamente. En otras pulseras busca Emitir frecuencia cardíaca o Broadcast HR. A veces hace falta iniciar un entrenamiento.
3. Abre PandaLink, permite Dispositivos cercanos y las notificaciones. Toca tu sensor en la lista. Si no aparece, pulsa Buscar sensores Bluetooth. La lista incluye equipos vinculados y dispositivos BLE cercanos, incluso algunos que no transmiten pulso. Selecciona solo tu equipo.
4. Cuando aparezca un número de BPM, deja PandaLink en segundo plano. En el mismo celular deja apagado el interruptor de envío Wi-Fi de PandaLink. En Geode → PandaPulse → Sensores → Conectar, elige J1, deja la clave vacía y pulsa Conectar en el modo PandaLink. Espera En vivo. No necesitas internet ni cuenta.
5. Al terminar pulsa Desconectar dentro del mod y Detener transmisión en PandaLink. La notificación también tiene un botón Detener.

## Windows o segundo celular

Conecta el teléfono y el equipo del juego a la misma red privada. En Windows ejecuta ipconfig y busca la dirección IPv4 del adaptador conectado. En Android mira los detalles de la red Wi-Fi del equipo que ejecuta GD. En PandaLink activa Enviar a otro equipo, escribe esa IPv4 y vuelve a tocar el sensor. En el mod escribe los 20 caracteres de la clave de PandaLink, en minúsculas, sin espacios. Pulsa Conectar. Mantén la hora de ambos equipos sincronizada. Permite a GD recibir tráfico en la red privada si Windows lo solicita. No abras puertos en el router.

Para 2P usa un Android por sensor. El segundo jugador marca J2 antes de tocar el sensor, y conecta con su propia clave en la pestaña J2. Ambos comparten diseño. Si el primer jugador usa el mismo móvil que ejecuta GD, solo el segundo necesita Wi-Fi. Selecciona el destino y jugador antes de tocar el sensor otra vez. Si Android cierra el proceso, la clave cambia.

## Compatibilidad y diagnóstico

Se admiten notificaciones del servicio Bluetooth LE Heart Rate 180D, característica 2A37, con pulsaciones de 8 o 16 bits. No todos los relojes ofrecen ese perfil. Un dispositivo puede aparecer en la búsqueda sin ofrecerlo. En Android 8 a 11 el escaneo puede requerir ubicación activa. Si hay cortes, comprueba ajuste de la pulsera, medición continua y restricciones de batería de PandaLink. Si otra app ocupa la conexión, cierra esa app y prueba otra vez. La medición de la Fit3 puede variar según firmware. No se ha hecho prueba física con tu unidad.

Si PandaLink indica BPM pero Geode muestra --, verifica jugador, destino, clave y firewall. El modo local usa solo 127.0.0.1. En red se usa UDP 39170 para J1 o 39171 para J2, con AES-256-GCM y una clave aleatoria por proceso. No publiques la clave. El mod descarta muestras antiguas o repetidas y oculta la lectura después de diez segundos sin datos. El indicador de PandaLink confirma el envío, no la recepción. La app transmite un sensor a la vez y requiere Android 8 o posterior.

## Pulsoid opcional

Cambiar modo alterna entre PandaLink, Client ID y token de Pulsoid. Pulsoid puede pedir BRO para autorizar esta integración. PandaLink funciona independientemente de esa suscripción.
## Pantalla
La esquina superior derecha deja sitio al botón de pausa. En los ajustes de Geode cambia posición X/Y y tamaño conjunto, latido estimado según BPM o fijo a 75, visibilidad, J2 y registro. El corazón es una animación basada en la frecuencia, no una detección individual de latidos. El número pasa de blanco a amarillo (120), naranja (140), rojo (160) y morado (180) en ambas direcciones.

## Historial
Pulso en la ficha del nivel muestra los nuevos mejores porcentajes en modo normal desde que se instaló, con la hora local del final del intento y el máximo de cada jugador. Se confirma al reiniciar o salir. El sensor sigue acumulando durante la pausa posterior a la muerte. Se excluyen práctica, Start Pos y test. En plataforma se usa el porcentaje que informa GD. El historial permanece en el dispositivo hasta borrarlo. Para dos jugadores, pide consentimiento antes de iniciar la sesión y de guardar datos. Puedes desactivar el guardado o borrar los registros por nivel. Ocultar el contador no desconecta las cuentas.

## Desarrollo
El módulo C++ se ocupa de la interfaz, los intentos y el historial. El cliente Rust usa HTTPS y WebSocket seguro, con dos sesiones en memoria, QR local y reconexión. Solo Pulsoid requiere internet. No hay servidor intermedio propio, dependencia de GDPulse ni credenciales en el repositorio. Revisa las pruebas y la compilación en GitHub Actions. Para verificar en dispositivo, prueba la reconexión, una muerte seguida de pausa y dos sensores distintos.
