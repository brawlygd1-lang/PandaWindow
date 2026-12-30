# PandaPulse · Lukas

Geode 6.1.0 / Geometry Dash 2.2091 · Android ARM64 y Windows x64

## Instalación y cuenta
Instala el .geode de tu plataforma desde downloads. En los ajustes de PandaPulse abre **Pulsoid → Conectar**. También se puede abrir desde la pausa o desde Pulso en la ficha de un nivel.

1. Inicia la transmisión de tu sensor desde Pulsoid.
2. En el primer uso, crea una aplicación en https://pulsoid.net/ui/api-clients y copia su **Client ID público** en el panel. Se guarda localmente para reutilizarlo. Nunca introduzcas el Client Secret. Alternativamente, usa ID / Token con un token personal autorizado para data:heart_rate:read. La disponibilidad de tokens manuales depende de tu cuenta.
3. Elige J1, pulsa Conectar y después Abrir Pulsoid o escanea el QR. Autoriza la lectura en Pulsoid. Para J2 vuelve al panel y repite con la otra cuenta en el otro teléfono. Cada QR es privado y temporal. No lo muestres en directo. El mismo ID público sirve para los dos jugadores.
4. El indicador En vivo confirma que llegan datos. Sin muestras recientes se muestra --. Desconectar termina la conexión del jugador elegido. El acceso dura hasta cerrar el juego. Para retirar el permiso concedido revisa también tu cuenta de Pulsoid.

## Pantalla
La esquina superior derecha deja sitio al botón de pausa. En los ajustes de Geode cambia posición X/Y y tamaño conjunto, latido estimado según BPM o fijo a 75, visibilidad, J2 y registro. El corazón es una animación basada en la frecuencia, no una detección individual de latidos. El número pasa de blanco a amarillo (120), naranja (140), rojo (160) y morado (180) en ambas direcciones.

## Historial
Pulso en la ficha del nivel muestra los nuevos mejores porcentajes en modo normal desde que se instaló, con la hora local del final del intento y el máximo de cada jugador. Se confirma al reiniciar o salir. El sensor sigue acumulando durante la pausa posterior a la muerte. Se excluyen práctica, Start Pos y test. En plataforma se usa el porcentaje que informa GD. El historial permanece en el dispositivo hasta borrarlo. Para dos jugadores, pide consentimiento antes de iniciar la sesión y de guardar datos. Puedes desactivar el guardado o borrar los registros por nivel. Ocultar el contador no desconecta las cuentas.

## Desarrollo
El módulo C++ se ocupa de la interfaz, los intentos y el historial. El cliente Rust usa HTTPS y WebSocket seguro, con dos sesiones en memoria, QR local y reconexión. Se requiere internet. No hay servidor intermedio propio, dependencia de GDPulse ni credenciales en el repositorio. Revisa las pruebas y la compilación en GitHub Actions. Para verificar en dispositivo, prueba la reconexión, una muerte seguida de pausa y dos sensores distintos.
