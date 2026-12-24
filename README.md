# PandaText 1.0.0

Compatible con Geode 6.1.0 y Geometry Dash 2.2091 en Android64 y Windows.

Entra a un nivel, pausa y pulsa PandaText (sobre los botones de PandaImages
y PandaWindow). Pulsa + Texto para escribir. Puedes utilizar varias líneas
y elegir un color de la paleta o introducir un código hexadecimal RGB.
Luego arrastra el texto, pellizca con dos dedos o arrastra el punto de
la esquina inferior derecha (también funciona con el ratón).

Capa cambia el texto seleccionado. Editar permite modificar contenido y color.
Congelar bloquea el movimiento y tamaño de todos los cuadros. Mover barra
alterna entre los bordes superior e inferior. Borrar requiere dos pulsaciones.
Guardar aplica el diseño a todos los niveles de este dispositivo; Cancelar
descarta únicamente los cambios de esta sesión de edición.

Los textos son overlays estáticos y nunca registran input durante el juego.
Son compatibles con el mismo esquema de pausa de PandaImages y PandaWindow.
El guardado es local, sin sincronización por la nube.
Cada cuadro admite hasta 240 caracteres (1024 bytes UTF-8).
La fuente de texto es la fuente chatFont de Geode/GD, por lo que su apariencia
y los glifos disponibles pueden variar con el texture pack.

El workflow de GitHub Actions compila Android64 y Win64.
