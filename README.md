# Frame Window Showcase

Mod de **Geode 6.1.0** para **Geometry Dash 2.2091**. Graba niveles clásicos en práctica, prueba los márgenes de sus pulsaciones y reproduce la ruta en modo normal con círculos numerados, estela y un contador por rangos.

## Medición acelerada en la versión 1.4.0

- **Medir** verifica la macro una vez y mantiene un checkpoint temporal antes de las variantes del clic. Reutiliza el tramo común y comprueba la trayectoria antes del cambio. Si el estado recuperado difiere, vuelve a probar desde el inicio. Al detectar tres fallos de restauración se desactiva la aceleración para esa medición. Puedes desactivar **Acelerar con checkpoints internos** en los ajustes.
- La barra muestra los clics terminados del rango elegido, incluidos los ya guardados. El tiempo aproximado se calcula tras tres clics nuevos y excluye las pausas. **Desde checkpoint** indica que se está reutilizando un tramo. **Desde inicio** aparece al principio del nivel o durante una prueba completa.
- El progreso se guarda cada cuatro clics o cuando se completa un clic y ha pasado un segundo. También se guarda al pausar, detener o salir. Para seguir, abre el mismo nivel y pulsa **Medir** con la misma macro y ajustes de medición. Las ventanas anteriores de la versión 1.3.1 siguen siendo compatibles. Si todo el rango ya está medido, puedes pasar a **Showcase**.
- Se dedican por defecto 5 ms por cuadro a la simulación. Ajusta **Tiempo de medicion por cuadro** si prefieres reducir la carga. El límite se comprueba entre pasos, así que una operación individual puede tardar más. Los checkpoints internos se descartan al terminar y no se usan al grabar.

## Grabación y reproducción

- Grabación pasiva en práctica. El juego procesa cada toque y cada suelta, incluso al morir. Al cargar el checkpoint, el mod conserva la cola de controles de Geometry Dash y rebobina únicamente el historial de la macro.
- Durante una grabación puedes abrir **Pausa → Frame Windows → Diagnostico**. Se muestran la muerte, la vuelta al checkpoint, el primer paso de física y el último cuadro de juego. T indica un toque activo, K una tecla de salto, B el botón de P1, S el salto pendiente, M la pulsación registrada y Q el número de órdenes en cola. El panel es local y no guarda coordenadas.
- En niveles de un jugador, los círculos se anclan al jugador visible aunque el dispositivo haya enviado el clic por el segundo control. La estela y los círculos usan las mismas coordenadas del nivel. En dual con controles separados se distingue a los dos jugadores.
- **Marcar el despegue del cubo** está activo por defecto. Si mantienes el botón en el aire, espera al salto para mostrar la ventana. Si sueltas sin saltar se usa la posición del clic. Al desactivarlo, la marca aparece al pulsar. El CSV siempre conserva el instante de la pulsación original.
- Cada ventana medida tiene un tono. De 11+ a 1 tick, los tonos bajan de 1480 a 185 Hz. Los golpes de 2 y 1 tick son los más graves. Puedes silenciarlos en **Sonido de frame window**. Para regenerar los ocho WAV y una muestra ordenada de fácil a difícil, ejecuta `python3 tools/make_cues.py muestra.wav`.

## Compilar desde GitHub

1. Extrae el ZIP y sube el contenido de `frame-window-showcase` a la raíz de un repositorio. `mod.json` y `CMakeLists.txt` deben quedar en la raíz. Incluye `.github/workflows/build.yml`, que algunos exploradores ocultan.
2. En GitHub abre **Actions → Build Frame Window Showcase**. El workflow corre al subir los archivos. También puedes usar **Run workflow** para ejecutarlo manualmente.
3. Al terminar, descarga **Frame-Window-Showcase-Android64** para el Galaxy S24 o A55, o **Frame-Window-Showcase-Win64** para PC. Extrae el archivo `.geode` del artefacto.
4. Dentro del juego, abre el menú de **Geode → Ajustes → Install From File**, elige el `.geode` y reinicia el juego.

Los jobs usan el SDK declarado en `mod.json` y una revisión fija de los bindings de GD 2.2091.

## Grabar y mostrar

1. Juega un nivel clásico oficial, online o local desde el inicio. El botón **Frame Windows** está en la esquina inferior derecha de la pausa.
2. Elige **Grabar practica**. Esto activa práctica y empieza a registrar desde el 0 %. Al morir o usar **Reiniciar** en pausa, la grabación se ajusta al punto al que vuelva el juego. Se descarta la parte fallida y se registran las órdenes del juego al reaparecer. Llegar al final guarda la macro automáticamente. Para guardar antes, usa **Pausa → Frame Windows → Guardar tramo**.
3. Si ya tienes una macro del mismo nivel, puedes usar **Importar** con un archivo GDR en JSON (`.gdr.json` o `.gdr` con contenido JSON). El mod comprueba que llega al final antes de guardarla. Usa la misma versión del nivel y sus objetos. Los formatos binarios y las correcciones de posición específicas de otros bots quedan fuera de este importador.
4. Elige **Showcase** para revisar la macro de corrido en modo normal. Las ventanas que ya mediste muestran círculos, contador y un click sonoro que usa el volumen de efectos del juego. El juego marca la reproducción automática como prueba. Puedes capturarla con el grabador de pantalla de tu Samsung.
5. Abre **Frame Windows → Medir** para calcular ventanas. El mod verifica una vez la ruta en modo normal y luego prueba variantes de los clicks de la macro guardada. Si falla la ruta original, muestra el tick de la muerte. Al terminar la medición se abre la pausa. Vuelve a **Frame Windows** para ver el resultado y elegir **Showcase**. **Detener** conserva las mediciones ya terminadas. Para medir por partes, usa **Medir desde el click** y **Medir hasta el click** con el mismo radio, horizonte y ajuste de soltada.

**Medicion rapida** confirma hasta 11 ticks válidos por click. Desactívala si necesitas probar el radio completo. **Tiempo de medicion por cuadro** regula cuánto tiempo se dedica a simular en cada cuadro. **Exportar CSV** guarda los resultados de cada click.

Al grabar, el juego recibe las pulsaciones directamente. Si mantienes el dedo sobre la pantalla, se respeta el comportamiento de la práctica normal. Puedes ocultar **Mostrar REC al grabar** y **Mostrar contadores en Showcase** en los ajustes. La medición usa reinicios reales del nivel y puede sumar intentos. El panel de medición cubre la partida mientras se prueban los márgenes.

Cada nivel se identifica por sus datos. Guardar otra grabación o importar una macro válida reemplaza la macro de ese nivel. Los resultados se asocian a la grabación y ajustes con los que se midieron.

## Cómo leer una medición

- Un tick de la rejilla de medición corresponde a **1/240 s**, aproximadamente **4,17 ms**. El video puede quedar a 60 FPS aunque el número del HUD use ticks de 240 TPS.
- Si un click admite **2 ticks antes** y **1 tick después**, su ventana es **4 ticks** al incluir el tick de referencia. El CSV muestra ambos márgenes.
- Un **+** significa que el radio configurado dejó al menos un extremo sin comprobar. Por ejemplo, **25+** indica un mínimo de 25 ticks consecutivos válidos.
- Por defecto, el mod prueba hasta **180 ticks (0,75 s)** tras el click. Con **Horizonte = 0**, prueba hasta el final de la macro. La prueba hasta el final puede tardar bastante. El detector cuenta la ventana continua alrededor del click grabado.
- El ajuste **Mantener duracion de la pulsacion** mueve juntos el click y su soltada. Con el ajuste apagado, la soltada conserva su tick. La elección cambia qué estás midiendo, especialmente en nave y wave.
- Para un replay reproducible, usa la misma versión del nivel y desactiva mods que alteren la física o el despacho de inputs, como CBF, el speedhack y noclip. El mod usa las colisiones de GD y detiene el análisis si detecta que la referencia pierde sincronía.

## Prueba rápida

En un nivel clásico corto, empieza a grabar y coloca un checkpoint en suelo plano. Muere manteniendo salto, suéltalo durante la muerte y espera sin tocar nada. Repite soltando después de aparecer. Prueba también Reiniciar desde pausa. Una vez que sueltes, el cubo debe dejar de encadenar saltos, igual que en práctica sin grabar. Tras volver al checkpoint, supera el tramo y guarda. Ejecuta **Medir** y luego **Showcase**. La reproducción debe seguir desde el inicio y mostrar los clicks de la ruta exitosa. Abre el CSV y comprueba que `width_ticks` equivale a `early_ticks + 1 + late_ticks`.

El test de cálculo de márgenes se ejecuta automáticamente en GitHub Actions. También se puede correr con un compilador C++23.

```bash
g++ -std=c++23 -Wall -Wextra -Werror -pedantic tests/timing.cpp -o timing-test
./timing-test
```
