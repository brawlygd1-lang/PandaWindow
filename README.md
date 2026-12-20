# Frame Window Showcase

Mod de **Geode 6.1.0** para **Geometry Dash 2.2091**. Graba una repetición de una copia local de un nivel clásico, prueba los márgenes de sus pulsaciones y reproduce la ruta con círculos numerados, estela y un contador por rangos.

## Compilar desde GitHub

1. Extrae el ZIP y sube el contenido de `frame-window-showcase` a la raíz de un repositorio. `mod.json` y `CMakeLists.txt` deben quedar en la raíz. Incluye `.github/workflows/build.yml`, que algunos exploradores ocultan.
2. En GitHub abre **Actions → Build Frame Window Showcase**. El workflow corre al subir los archivos. También puedes usar **Run workflow** para ejecutarlo manualmente.
3. Al terminar, descarga **Frame-Window-Showcase-Android64** para el Galaxy S24 o A55, o **Frame-Window-Showcase-Win64** para PC. Extrae el archivo `.geode` del artefacto.
4. Dentro del juego, abre el menú de **Geode → Ajustes → Install From File**, elige el `.geode` y reinicia el juego.

Los jobs usan el SDK declarado en `mod.json` y una revisión fija de los bindings de GD 2.2091.

## Grabar y mostrar

1. Abre una copia en **Mis niveles**. En la pantalla de esa copia, usa el botón de jugar. El mod trabaja en el juego de una copia local clásica.
2. Pausa y abre **Frame Windows → Grabar**. El nivel reinicia y recoge pulsaciones y soltadas. Si mueres, graba el siguiente intento. Llegar al final guarda la macro automáticamente. Para probar una sección, usa **Pausa → Frame Windows → Guardar tramo**.
3. Si ya tienes una macro del mismo nivel, puedes usar **Importar** con un archivo GDR en JSON (`.gdr.json` o `.gdr` con contenido JSON). El mod la reproduce hasta el final para comprobarla antes de guardarla. Usa la misma versión de la copia y sus objetos. Los formatos binarios y las correcciones de posición específicas de otros bots quedan fuera de este importador.
4. Abre **Frame Windows → Medir**. La prueba valida la repetición original antes de mover inputs. **Detener** conserva las mediciones ya terminadas. Para niveles largos, usa los ajustes **Medir desde el click** y **Medir hasta el click** para medir por partes. Mantén el mismo radio, horizonte y ajuste de soltada entre lotes.
5. Elige **Showcase** para repetir la macro con los círculos y el contador. En tu Samsung, inicia el grabador de pantalla antes de abrir **Showcase** para obtener el video con el HUD. **Exportar CSV** guarda los resultados en una tabla.

Cada copia se identifica por sus datos de nivel. Guardar otra grabación o importar una macro válida reemplaza la macro de esa copia. Los resultados anteriores se asocian a la grabación y ajustes con los que se midieron.

## Cómo leer una medición

- Un tick de la rejilla de medición corresponde a **1/240 s**, aproximadamente **4,17 ms**. El video puede quedar a 60 FPS aunque el número del HUD use ticks de 240 TPS.
- Si un click admite **2 ticks antes** y **1 tick después**, su ventana es **4 ticks** al incluir el tick de referencia. El CSV muestra ambos márgenes.
- Un **+** significa que el radio configurado dejó al menos un extremo sin comprobar. Por ejemplo, **25+** indica un mínimo de 25 ticks consecutivos válidos.
- Por defecto, el mod prueba hasta **180 ticks (0,75 s)** tras el click. Con **Horizonte = 0**, prueba hasta el final de la macro. La prueba hasta el final puede tardar bastante. El detector cuenta la ventana continua alrededor del click grabado.
- El ajuste **Mantener duracion de la pulsacion** mueve juntos el click y su soltada. Con el ajuste apagado, la soltada conserva su tick. La elección cambia qué estás midiendo, especialmente en nave y wave.
- Para un replay reproducible, usa la misma copia y desactiva mods que alteren la física o el despacho de inputs, como CBF, el speedhack y noclip. El mod usa las colisiones de GD y detiene el análisis si detecta que la referencia pierde sincronía.

## Prueba rápida

En un nivel clásico corto, graba un salto, guarda el tramo y ejecuta **Medir**. En **Showcase** debe aparecer el círculo sobre el punto de la pulsación y aumentar una categoría del contador. Abre el CSV y comprueba que `width_ticks` equivale a `early_ticks + 1 + late_ticks`.

El test de cálculo de márgenes se ejecuta automáticamente en GitHub Actions. También se puede correr con un compilador C++23.

```bash
g++ -std=c++23 -Wall -Wextra -Werror -pedantic tests/timing.cpp -o timing-test
./timing-test
```
