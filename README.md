# nautilus-sidebar-icons

Elige el icono que muestra cada atajo en el panel lateral de Nautilus, entre los
iconos que usa el propio panel o cargando una imagen tuya.


## El problema

En Nautilus 51 los marcadores del panel lateral se dibujan siempre con
`folder-symbolic`; `metadata::custom-icon` (el icono personalizado de
Propiedades) solo se aplica a la vista principal. No hay ajuste ni clave de
configuración que lo cambie: en `src/nautilus-bookmark.c`, `get_native_icon()`
solo distingue carpetas XDG del resto, y `nautilus-sidebar.c` enlaza la fila a
ese `symbolic-icon`.

Esta extensión lo resuelve en dos piezas:

1. **Menú contextual**: clic derecho en una carpeta → *Icono del panel lateral…*
   Abre un selector con los iconos del panel, un botón para cargar una imagen y
   otro para volver al icono predeterminado.
2. **Aplicador**: un temporizador ligero (1 s) recorre las filas del panel y
   pone en `start-icon` lo que diga el metadato `metadata::sidebar-icon`.

## Requisitos

- Nautilus 4x (probado en 51.1 / Fedora 45)
- `gcc`, `make`, cabeceras de GTK 4 (`gtk4-devel`)
- `libnautilus-extension.so.4` (viene con Nautilus)

## Compilar e instalar

Sin clonar el repositorio (descarga el código, lo compila y lo instala):

```bash
curl -fsSL https://raw.githubusercontent.com/jlcampana/gnome.nautilus.sidebar-icons/main/install.sh | bash
```

Desde una copia del repositorio:

```bash
make
make test             # test de humo: aplica/restaura iconos y construye el diálogo
./install.sh          # pide la contraseña para copiar a /usr/lib64
```

El `.so` va a `/usr/lib64/nautilus/extensions-4/`, que es el único directorio
del que Nautilus carga extensiones (no hay directorio de usuario ni variable de
entorno). Después:

```bash
nautilus -q           # el script ya lo hace
```

## Uso

1. Clic derecho en una carpeta (en la vista principal) → **Icono del panel
   lateral…**
2. Elige uno de los iconos simbólicos, o **Cargar imagen…** (PNG, SVG, JPEG,
   WebP), o **Predeterminado** para quitarlo.
3. El panel se actualiza en menos de un segundo.

Las imágenes que cargues se copian a `~/.local/share/nautilus-sidebar-icons/`
para que no se rompan si mueves o borras el original.

## Dónde se guarda

En el metadato GVfs de la carpeta:

```bash
gio info -a metadata::sidebar-icon ~/Projects
# metadata::sidebar-icon: folder-pictures-symbolic

gio set ~/Projects metadata::sidebar-icon folder-videos-symbolic
gio set -t unset ~/Projects metadata::sidebar-icon    # volver al predeterminado
```

También funciona con una ruta absoluta o un `file://` a una imagen:

```bash
gio set ~/Projects metadata::sidebar-icon "file:///home/pandi/icono.svg"
```

## Añadir más iconos al selector

Edita el array `ICON_NAMES` en `src/sidebar-icons.c`, recompila e instala. Se
omiten automáticamente los nombres que no existan en el tema activo.

## Limitaciones

- Es un **hack**: toca tipos privados (`NautilusSidebar` y
  `NautilusSidebarRow`) que no forman parte de la API de extensiones. Una
  actualización de Nautilus puede cambiar los nombres y dejar de funcionar sin
  más aviso. Si pasa, `G_MESSAGES_DEBUG=all nautilus` y busca `sidebar-icons`.
- Solo aplica a filas del panel con URI propio (marcadores, Inicio, montajes…),
  no a "Recientes" o "Destacados", que son ubicaciones virtuales.
- Los iconos simbólicos son monocromos por diseño; una imagen propia se dibuja
  tal cual, a tamaño de icono del panel.
- El metadato es por carpeta: el icono también se ve en la vista principal si
  además pusiste uno con Propiedades.
- Sin `libnautilus-extension-devel` el proyecto usa
  `src/nautilus-extension-compat.h`, un conjunto mínimo de declaraciones ABI. Si
  prefieres los headers oficiales, instala el paquete y cambia el include.

## Desinstalar

```bash
./uninstall.sh
```

## Alternativa sin recompilar nada

El parche "correcto" son ~10 líneas en `get_native_icon()` para que lea
`metadata::custom-icon`, pero requiere recompilar Nautilus o su RPM. Ver la
conversación: es candidato directo a merge request en
`gitlab.gnome.org/GNOME/nautilus`.
