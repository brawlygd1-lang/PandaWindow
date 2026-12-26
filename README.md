# PandaKeys v1.0.1

Mini mod independiente de Lukas para Geometry Dash 2.2091 / Geode 6.1.0, Android ARM64 y Windows x64.

## Uso
1. Instala el archivo .geode de tu plataforma (no el ZIP de código).
2. Geode > Installed > PandaKeys > Settings. Conecta tu teclado físico.
3. Toca la tecla de cada ajuste, pulsa la tecla deseada y confirma. Aplica los cambios.
4. Por defecto: Space = salto; E = siguiente Start Pos; Q = anterior Start Pos.
5. En niveles con varios Start Pos se navega de izquierda a derecha, incluido el inicio natural. Se usa el cambio nativo de Start Pos. Cambiar de Start Pos reinicia el intento deliberadamente.
6. En niveles sin Start Pos, anterior/siguiente no hacen nada. Los controles táctiles originales y las teclas originales de GD siguen disponibles, a menos que una tecla sea utilizada por PandaKeys.
7. Evita asignar la misma tecla a varias acciones. Si coincide, se prioriza el salto, luego siguiente y por último anterior. Los atajos solo actúan durante el juego. Las teclas que Android reserva para el sistema pueden no llegar al juego.

Sin hilos de fondo, polling ni tareas por frame. Usa eventos de teclado de Geode y la cola de input nativa con timestamp. Se ignora la repetición del teclado y se cancela el salto del mod al morir, pausar, reiniciar o salir. Se admite más de una tecla para saltar.

## v1.0.1
- Recupera las tres teclas después de reanudar o reiniciar desde pausa.
- El estado del teclado se calcula desde el nivel actual y no desde una referencia registrada únicamente al entrar al nivel.
- Conserva los ajustes de teclas existentes y cancela pulsaciones retenidas durante las transiciones.

## Compilar
GitHub Actions compila Android64 y Win64 por separado, con SDK y bindings fijados.
Pruebas sin GD: `g++ -std=c++23 -Wall -Wextra -Werror -pedantic tests/keys.cpp -o keys-test && ./keys-test`.

El paquete compilado debe contener mod.json y el binario de la plataforma en la raíz. La compatibilidad real del teclado depende de que el Geode Launcher entregue sus eventos; probar con el dispositivo físico antes de usar para una grabación importante.
