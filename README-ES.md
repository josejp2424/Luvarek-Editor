# Luvarek Editor

[English](README.md) · [Historial de cambios](CHANGELOG.md)

Luvarek Editor es un editor ligero de texto y código, escrito en C++ y Qt6, que utiliza Neovim como motor de edición integrado.

Desarrollado por Essora Project para Luvarek Desktop, combina una interfaz gráfica limpia y familiar con las capacidades de edición de Neovim, sin necesidad de utilizar una terminal ni conocer los comandos de Vim para la edición cotidiana.

Está basado en Essora Editor 0.0.22 y se desarrolla como una aplicación independiente.

**Versión actual:** 0.1.3

## Capturas de pantalla

### Resaltado de sintaxis nativo

![Luvarek Editor mostrando un script Shell con resaltado de sintaxis nativo de Neovim](screenshots/syntax-highlighting.webp)

Detección automática del lenguaje y resaltado de sintaxis, con colores adaptados al tema claro u oscuro activo.

### Pantalla de bienvenida

![Pantalla de bienvenida de Luvarek Editor](screenshots/welcome.webp)

### Acerca de Luvarek Editor

![Diálogo Acerca de Luvarek Editor 0.1.3](screenshots/about.webp)

## Características

- Motor Neovim integrado con interfaz nativa Qt6.
- Detección automática del tipo de archivo y resaltado de sintaxis, con selección manual del lenguaje.
- Compatibilidad con scripts Shell, C, C++, Python, Lua, Markdown, JSON, YAML y otros lenguajes soportados por Neovim.
- Edición de múltiples documentos mediante pestañas.
- Búsqueda, búsqueda de todas las coincidencias y reemplazo individual o global de texto.
- Búsqueda con distinción de mayúsculas y minúsculas, palabras completas y expresiones regulares.
- Reemplazo en el documento actual, el texto seleccionado o todos los documentos abiertos.
- Guardar, Guardar como, Guardar todo y renombrar archivos.
- Menú contextual con acciones de edición habituales.
- Números de línea, ajuste de texto, navegación por líneas y barras de desplazamiento sincronizadas.
- Arrastrar y soltar archivos, integración con el portapapeles y protección ante cambios sin guardar.
- Integración automática con temas claros y oscuros.
- Icono propio e interfaz multilingüe.

## Integración con el escritorio

Luvarek Editor respeta la paleta Qt, las fuentes y los iconos del sistema sin imponer un estilo de escritorio específico ni necesitar KDE Frameworks.

Al ejecutarse con privilegios administrativos, puede heredar la apariencia del usuario original mediante el protocolo de paleta de ROX-Filer2-QT o la configuración de temas de Luvarek, cuando se logra identificar su sesión de forma fiable. La configuración del editor y de Neovim de root permanece separada.

El editor está desarrollado para Linux y puede ejecutarse bajo X11 o Wayland con el complemento de plataforma Qt apropiado.

## Atajos de teclado

| Atajo | Acción |
| --- | --- |
| Ctrl+N | Nuevo documento |
| Ctrl+O | Abrir archivo |
| Ctrl+S | Guardar |
| Ctrl+Shift+S | Guardar todos los documentos abiertos |
| Ctrl+W | Cerrar documento |
| Ctrl+F | Buscar |
| Ctrl+H / Ctrl+R | Buscar y reemplazar |
| Ctrl+K | Búsqueda rápida |
| F3 / Shift+F3 | Coincidencia siguiente / anterior |
| Ctrl+L / Ctrl+G | Ir a línea |
| Ctrl+Z / Ctrl+Y | Deshacer / rehacer |
| Ctrl+Q | Salir |

## Compilación e instalación

### Requisitos

- Linux
- Compilador C++20 y CMake
- Archivos de desarrollo de Qt6 Widgets (Qt6 de Essora o del sistema)
- Neovim 0.9 o posterior
- Herramientas de empaquetado Debian (para crear el DEB)

Clonar el repositorio:

```bash
git clone https://github.com/josejp2424/Luvarek-Editor.git
cd Luvarek-Editor
./build.sh
```

El paquete Debian se genera en `dist/`. Instalar el paquete generado con el gestor de paquetes preferido.

Si existe `/opt/essora/qt6`, el script de compilación lo selecciona automáticamente. Para utilizar Qt6 de la distribución:

```bash
QT_PREFIX= ./build.sh
```

Para seleccionar otra instalación de Qt6:

```bash
QT_PREFIX=/ruta/a/qt6 ./build.sh
```

Una compilación enlazada con Qt6 de Essora requiere el runtime compatible de Essora Qt6 en el sistema de destino. El script comprueba las rutas de las bibliotecas Qt del ejecutable instalado cuando utiliza un prefijo Qt personalizado.

Para Wayland, instalar el complemento de plataforma Qt6 Wayland apropiado.

### Pruebas

```bash
ctest --test-dir build --output-on-failure
```

El source incluye pruebas de recursos, comunicación MsgPack, operaciones del motor Neovim y una prueba gráfica básica en X11. Esta última requiere Xvfb y xdotool.

## Idiomas

Inglés, árabe, catalán, alemán, español, francés, italiano, portugués, húngaro, japonés, ruso y chino.

La aplicación detecta automáticamente el idioma del sistema y utiliza inglés como idioma alternativo.

## Estado del proyecto

Luvarek Editor está en desarrollo activo. El historial de documentos, la detección de cambios externos en archivos, la instancia única, el selector de modo Vim y las funciones restantes del menú de Essora Editor son áreas previstas para seguir desarrollando, no funciones de la 0.1.3.

## Licencia

Luvarek Editor se distribuye bajo la [GNU General Public License v3.0 o posterior](LICENSE).

Basado en Essora Editor 0.0.22, con el protocolo de apariencia de Luvarek Desktop 0.1.7. La búsqueda y algunas traducciones se heredan de Essora Editor; las traducciones derivadas de Geany conservan el crédito a sus colaboradores bajo la licencia GPL aplicable.

Neovim es una dependencia externa y no se incluye dentro de la aplicación.

## Essora Project

- [Luvarek Desktop](https://github.com/josejp2424/luvarek-desktop)
- [ROX-Filer2-QT](https://github.com/josejp2424/Rox-Filer2-QT)

**Freedom to Create. Freedom to Explore.**
