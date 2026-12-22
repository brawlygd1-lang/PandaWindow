# Frame Window Showcase

Mod de **Geode 6.1.0** para **Geometry Dash 2.2091**. Graba niveles clásicos en práctica, prueba los márgenes de sus pulsaciones y reproduce la ruta en modo normal con círculos numerados, estela y un contador por rangos.

## Versión 1.7.0

- En **Grabar práctica**, Reiniciar usa el último checkpoint disponible y mantiene la grabación. En **Showcase**, Reiniciar reproduce la misma macro desde el 0 %.
- **Medir** detecta en qué forma estaba el jugador al soltar el botón. En wave prueba también la soltada, dejando fija la pulsación. **R1** identifica una soltada de un tick y **R2** una de dos. Las soltadas y las pulsaciones suman en la misma tabla y usan los mismos sonidos. El rango de clics conserva su numeración original. En dual compartido se evalúa una sola soltada si al menos un jugador está en wave.
- Al actualizar desde 1.6.0, usa **Medir** una vez sobre la misma macro para añadir las soltadas. Las mediciones compatibles de pulsaciones se recuperan por su número original. El CSV usa la columna `event` para distinguir `press` y `wave_release`.
- El botón **Tabla** debajo del control de tamaño cambia entre seis posiciones. La elección queda guardada.
- Solo se muestran, cuentan, exportan y reproducen ventanas confirmadas de 1 a 10. El motor comprueba ticks consecutivos, sin muestreo de extremos. Con **Medición rápida** se detiene al confirmar once válidos. El radio predeterminado de 12 cubre las ventanas de interés.
- En Turbo se agrupan hasta 16 pasos entre eventos después del cambio ensayado, antes 4. Se respetan los límites de los inputs y se vuelve a pasos individuales ante cambios de tiempo inesperados. Durante la medición se oculta la capa de objetos que está detrás del panel y se intenta recuperar otro checkpoint si falla uno local. El presupuesto por cuadro y el horizonte se mantienen. Una ruta con mucha wave puede necesitar más pruebas por las nuevas soltadas.

## Versión 1.6.0

- Audio y contadores se disparan una sola vez en el tick de la pulsación medida. Las ventanas exactas de 1 o 2 ticks no esperan a que el cubo despegue. Las demás marcas pueden alinearse visualmente hasta 8 ticks, sin retrasar el sonido.
- El motor Android prepara sus salidas al arrancar. Los clips se recortan en memoria hasta 5 ms antes del inicio audible. Los archivos personalizados no se cambian. Un efecto de 1/2 ticks tiene prioridad sobre los ordinarios y el siguiente efecto crítico reemplaza al anterior si todavía está sonando.
- Medir conserva hasta seis puntos espaciados de la trayectoria verificada y dos puntos cercanos al clic. Si uno falla, se descarta y prueba un punto anterior. Las tandas de física del recorrido sin cambios pueden abarcar 24 ticks en Turbo (antes 12), sin cruzar inputs o comprobaciones. Si no reproducen la referencia, se reducen automáticamente; se repite la variante pendiente sin alterar el resultado.
- El panel muestra los segundos de juego omitidos por checkpoints en pruebas completadas. No es tiempo real ahorrado. El presupuesto máximo de 24 ms, los 240 TPS, el radio y el horizonte se conservan. El beneficio depende de los checkpoints que funcione en el nivel.

## Sonidos personalizados en la versión 1.5.3

- Al elegir un video, PandaWindow busca automáticamente el primer sonido audible y selecciona hasta cinco segundos desde ese punto. **Buscar sonido** repite la búsqueda desde la posición de Inicio, hasta un minuto de pista o el límite de tiempo de búsqueda. Puedes ajustar el resultado antes de guardarlo.
- En Android el reproductor de clips usa una salida PCM de Android separada del mezclador de GD. **Volumen PandaWindow** (75 % inicialmente) es independiente del volumen de efectos del juego. El volumen multimedia del celular debe estar activo. Los sonidos originales y personalizados usan la misma salida. El reproductor reutiliza cuatro canales y da prioridad a los efectos críticos.
- El motor y los ajustes de práctica, medición y trayectoria se mantienen. Los archivos de audio válidos siguen siendo compatibles. Si un recorte guardado estaba en silencio, es necesario elegir el video de nuevo y guardarlo después de escuchar el tramo audible.

## Sonidos personalizados

**Pausa → Frame Windows → Sonidos** permite comprobar por separado **1 frame** y **2 frames**. Abre cada uno y toca **Escuchar**. Si ya aparece **Personalizado** y se oye tu recorte, puedes usarlo directamente. Si falta o está en silencio, elige el video, ajusta el inicio al golpe y pulsa **Guardar**. Al guardar, PandaWindow verifica el WAV, lo carga y lo reproduce. Los recortes válidos anteriores se pueden seguir usando.

Los clips personalizados se precargan en memoria al iniciar el Showcase. El reproductor usa Volumen PandaWindow. Revisa **Sonido de frame window** en los ajustes del mod. Durante el Showcase, **Diagnostico** muestra qué sonido cargó para 1 y 2 frames o el primer problema detectado. Si falla un recorte se usa el sonido original de ese margen.

## Cambios de la versión 1.5.1

- En **Showcase**, una diferencia de posición o de modo dual queda registrada en **Pausa → Frame Windows → Diagnostico**. La reproducción sigue con las pulsaciones originales y las colisiones de GD. El mod no mueve al jugador para corregir la ruta. Si la ruta cambia, las ventanas visibles siguen siendo las medidas en la original.
- Una muerte real detiene la reproducción. En una macro completa, el juego puede alcanzar la meta hasta dos segundos después del tick previsto, dentro del límite de diez minutos. Un tramo parcial sigue terminando en su tick guardado.
- **Medir** mantiene su verificación estricta para evitar que se mezclen resultados de rutas distintas.

## Controles

- En **Pausa → Frame Windows**, la barra **Práctica** ajusta la velocidad de grabación del 10 al 100 % en pasos de 5 %. Empieza al 100 %. También puedes cambiarla mientras grabas. La canción de práctica baja de tono al ralentizarse. La macro conserva los tiempos del juego y el Showcase se reproduce a velocidad normal. Evita combinarlo con otro control de velocidad.
- **Reiniciar** desde la pausa durante el Showcase vuelve al 0 % con la misma macro y limpia círculos y contadores. Durante **Grabar práctica**, ese botón vuelve al último checkpoint disponible. Una muerte normal sigue usando el checkpoint de práctica. Usa **Detener** para salir.
- La barra **Contadores** permite elegir entre 70 y 200 %. La separación de las filas se adapta al tamaño. Si los ocultaste en los ajustes, activa **Mostrar contadores en Showcase**.
- **Sonidos** permite ajustar cada margen de 1 a 10 frames por separado. Los contadores usan siete colores. Elige uno y pulsa **Escuchar** para oír el sonido actual o **Usar original** para restaurar solo ese rango. El mod incluye cinco notas de metalófono y dos impactos originales.
- En Android, **Elegir archivo** admite audio y videos locales. Prueba WAV, MP3, OGG, FLAC, AAC, M4A, MP4, MKV o WebM. Se usa la primera pista de audio y la compatibilidad depende del códec del teléfono. En Windows usa un archivo de audio compatible con FMOD.
- Ajusta **Inicio** y **Duración**. **Zoom** amplía la zona en torno al inicio elegido. Los botones + y − mueven 10 ms. **Escuchar** reproduce la selección. **Guardar** instala solo el recorte, de hasta cinco segundos, para el próximo Showcase. El archivo de origen queda intacto. Para editar de nuevo selecciona el original. El ajuste general **Sonido de frame window** debe estar activo para oír los efectos durante la reproducción.
- Para niveles largos, **Medir** reutiliza la macro, modifica solo los eventos afectados y conserva hasta seis puntos de referencia y dos checkpoints cercanos. Si falla el reciente, prueba el anterior antes de volver al inicio. Con 400 clics o más agrupa hasta 16 resultados por escritura y sigue guardando al completar un clic tras un segundo. Turbo conserva los límites de la versión anterior.

## Medición acelerada

- **Turbo al medir** viene activado. Solo durante **Medir**, el mod dedica más tiempo por cuadro a simular el nivel y agrupa pasos de física entre eventos. Conserva la rejilla de 240 ticks por segundo. La práctica y el Showcase mantienen su velocidad habitual.
- **Turbo 6.0x**, por ejemplo, significa que el juego simuló seis segundos por cada segundo real durante la última muestra. Cada clic requiere varias pruebas. El tiempo total depende del nivel, del celular y de cuánto recorrido se pueda reutilizar.
- **CP OK** cuenta las pruebas terminadas desde un checkpoint interno. **Inicio** puede aparecer en los primeros clics. Si falla un checkpoint, el panel indica el motivo, se repite la variante pendiente desde otro punto o desde el inicio y se prueban otros puntos más adelante. **Acelerar con checkpoints internos** controla esta función.
- La barra cuenta los clics terminados, incluidos los ya guardados. El tiempo aproximado aparece tras tres clics nuevos y excluye las pausas. El mod guarda el progreso cada 32 eventos o al terminar un clic tras un segundo, y también al pausar, detener o salir. Para continuar, pulsa **Medir** con la misma macro, radio, horizonte y ajustes de soltada y medición rápida. Puedes cambiar Turbo y conservar los resultados anteriores.
- Si el celular se calienta o la pausa tarda en responder, reduce **Tiempo de medicion por cuadro** o desactiva Turbo. Con Turbo el presupuesto base se multiplica por cuatro hasta un máximo de 24 ms, con 20 ms por defecto. El límite se comprueba entre operaciones y un reinicio puede tardar más. Para parar usa **Pausa → Frame Windows → Detener**.

## Grabación y reproducción

- Grabación pasiva en práctica. El juego procesa cada toque y cada suelta, incluso al morir. Al cargar el checkpoint, el mod conserva la cola de controles de Geometry Dash y rebobina únicamente el historial de la macro.
- Durante una grabación puedes abrir **Pausa → Frame Windows → Diagnostico**. Se muestran la muerte, la vuelta al checkpoint, el primer paso de física y el último cuadro de juego. T indica un toque activo, K una tecla de salto, B el botón de P1, S el salto pendiente, M la pulsación registrada y Q el número de órdenes en cola. El panel es local y no guarda coordenadas.
- En niveles de un jugador, los círculos se anclan al jugador visible aunque el dispositivo haya enviado el clic por el segundo control. La estela y los círculos usan las mismas coordenadas del nivel. En dual con controles separados se distingue a los dos jugadores.
- **Marcar el despegue del cubo** está activo por defecto. Si mantienes el botón en el aire, permite alinear el círculo hasta 8 ticks cuando se detecta un salto. Los efectos y contadores se disparan inmediatamente y las ventanas de 1 y 2 se dibujan al pulsar. Si no se detecta un salto se usa la posición del clic. Al desactivarlo, la marca aparece al pulsar. El CSV siempre conserva el instante de la pulsación original.
- Cada ventana medida tiene un tono. Los tonos incluidos bajan desde 1244,51 Hz hasta 130,81 Hz y duran de 0,47 a 1,12 segundos. Los golpes de 2 y 1 tick son los más graves. Puedes silenciarlos en **Sonido de frame window**. Para regenerar los ocho WAV y una muestra ordenada de fácil a difícil, ejecuta `python3 tools/make_cues.py muestra.wav`.

## Compilar desde GitHub

1. Extrae el ZIP y sube el contenido de `frame-window-showcase` a la raíz de un repositorio. `mod.json` y `CMakeLists.txt` deben quedar en la raíz. Incluye `.github/workflows/build.yml`, que algunos exploradores ocultan.
2. En GitHub abre **Actions → Build Frame Window Showcase**. El workflow corre al subir los archivos. También puedes usar **Run workflow** para ejecutarlo manualmente.
3. Al terminar, descarga **Frame-Window-Showcase-Android64** para el Galaxy S24 o A55, o **Frame-Window-Showcase-Win64** para PC. Extrae el archivo `.geode` del artefacto.
4. Dentro del juego, abre el menú de **Geode → Ajustes → Install From File**, elige el `.geode` y reinicia el juego.

Los jobs usan el SDK declarado en `mod.json` y una revisión fija de los bindings de GD 2.2091.

## Grabar y mostrar

1. Juega un nivel clásico oficial, online o local desde el inicio. El botón **Frame Windows** está en la esquina inferior derecha de la pausa.
2. Elige **Grabar practica**. Esto activa práctica y empieza a registrar desde el 0 %. Al morir se vuelve al checkpoint. **Reiniciar** en pausa usa el checkpoint actual si existe, sin desactivar la grabación. Se descarta la parte fallida y se registran las órdenes del juego al reaparecer. Llegar al final guarda la macro automáticamente. Para guardar antes, usa **Pausa → Frame Windows → Guardar tramo**.
3. Si ya tienes una macro del mismo nivel, puedes usar **Importar** con un archivo GDR en JSON (`.gdr.json` o `.gdr` con contenido JSON). El mod comprueba que llega al final antes de guardarla. Usa la misma versión del nivel y sus objetos. Los formatos binarios y las correcciones de posición específicas de otros bots quedan fuera de este importador.
4. Elige **Showcase** para revisar la macro de corrido en modo normal. Las ventanas que ya mediste muestran círculos, contador y un click sonoro que usa el volumen de PandaWindow. El juego marca la reproducción automática como prueba. Puedes capturarla con el grabador de pantalla de tu Samsung.
5. Abre **Frame Windows → Medir** para calcular ventanas. El mod verifica una vez la ruta en modo normal y luego prueba variantes de los clicks de la macro guardada. Si falla la ruta original, muestra el tick de la muerte. Al terminar la medición se abre la pausa. Vuelve a **Frame Windows** para ver el resultado y elegir **Showcase**. **Detener** conserva las mediciones ya terminadas. Para medir por partes, usa **Medir desde el click** y **Medir hasta el click** con el mismo radio, horizonte y ajuste de soltada.

**Medicion rapida** confirma hasta 11 ticks válidos por click. Desactívala si necesitas probar el radio completo. **Tiempo de medicion por cuadro** regula cuánto tiempo se dedica a simular en cada cuadro. **Exportar CSV** guarda las ventanas confirmadas de 1 a 10.

Al grabar, el juego recibe las pulsaciones directamente. Si mantienes el dedo sobre la pantalla, se respeta el comportamiento de la práctica normal. Puedes ocultar **Mostrar REC al grabar** y **Mostrar contadores en Showcase** en los ajustes. La medición usa reinicios reales del nivel y puede sumar intentos. El panel de medición cubre la partida mientras se prueban los márgenes.

Cada nivel se identifica por sus datos. Guardar otra grabación o importar una macro válida reemplaza la macro de ese nivel. Los resultados se asocian a la grabación y ajustes con los que se midieron.

## Cómo leer una medición

- Un tick de la rejilla de medición corresponde a **1/240 s**, aproximadamente **4,17 ms**. El video puede quedar a 60 FPS aunque el número del HUD use ticks de 240 TPS.
- Si un click admite **2 ticks antes** y **1 tick después**, su ventana es **4 ticks** al incluir el tick de referencia. El CSV muestra ambos márgenes.
- Si el radio deja un extremo sin comprobar, se oculta la ventana incompleta. Usa un radio de al menos 10 para distinguir las ventanas de 1 a 10.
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
