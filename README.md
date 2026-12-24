# PandaImages

PandaImages 1.2.0  |  Geode 6.1.0  |  Geometry Dash 2.2091

INSTALAR
Extrae la carpeta Android64 para el celular o Win64 para Windows.
En Geode, abre Ajustes > Install From File. Elige el archivo .geode
de tu plataforma y reinicia el juego. PandaImages es independiente
de PandaWindow y tiene su propio botón en la pausa.

EDITAR
1. En cualquier nivel abre la pausa y toca PandaImages.
2. Toca + Imagen para elegir un archivo local.
3. Arrastra con un dedo o con el mouse. Para escalar, pellizca con dos
   dedos o arrastra el punto de la esquina inferior derecha.
4. Toca Capa para recorrer imágenes superpuestas. Congelar bloquea
   todas las imágenes a la vez. Liberar permite volver a moverlas.
   Mover barra alterna el borde en que aparecen los controles.
5. Toca Guardar. La distribución se usa en todos los niveles de este
   dispositivo. Cancelar descarta los cambios. Para quitar una imagen,
   pulsa Borrar dos veces y luego Guardar. Se conserva el archivo original.

DURANTE EL JUEGO
Las imágenes se quedan en su lugar, incluso si no usaste Congelar.
Los toques sobre ellas pasan al juego. Las animaciones se repiten sin audio.
El guardado es local en cada dispositivo. No hay sincronización por la nube.

ARCHIVOS
PNG, JPG/JPEG, BMP, TGA y GIF de hasta 6 segundos. MP4, M4V y MOV de hasta 6 segundos si el
sistema puede decodificarlos. Prueba H.264 en MP4 para video. En Android
la importación de videos requiere Android 8.1 o posterior.
Sin límite fijo de elementos ni de memoria total impuesto por el mod.
La capacidad real depende de la memoria, GPU y espacio del dispositivo.
Archivo de origen de hasta 32 MiB. Las imágenes
estáticas se ajustan a 1536 px de lado mayor y las animaciones a 240 px
y hasta 20 fps. Las animaciones largas o pesadas pueden exceder el límite
de 32 MiB por elemento de píxeles preparados.
Las imágenes que no puedan cargarse conservan su lugar en el guardado.
Las imágenes muy grandes se deben reducir antes de importarlas.
Para reducir la carga, usa imágenes fijas o animaciones pequeñas.

CÓDIGO
https://github.com/brawlygd1-lang/PandaWindow/tree/panda-images
La rama panda-images se compila con GitHub Actions.


## Compilar

GitHub Actions genera Android64 y Win64. El SDK de Geode y la revisión de bindings se fijan en el workflow. Para compilar localmente configura GEODE_SDK para la plataforma elegida. El código incluye stb_image 2.34 (nothings/stb, revisión 21866938dc8288aec83f31bb02e655a0d3847cd7). Su licencia se encuentra en vendor/stb_image.h.
