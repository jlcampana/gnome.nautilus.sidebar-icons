#!/usr/bin/env bash
# Instala la extensión en el directorio de extensiones de Nautilus.
#   ./install.sh                                  desde una copia del repositorio
#   curl -fsSL https://raw.githubusercontent.com/jlcampana/gnome.nautilus.sidebar-icons/main/install.sh | bash
# Con curl | bash descarga el código del repositorio a un directorio temporal y lo compila allí.
set -euo pipefail

ORIGEN="${SIDEBAR_ICONS_ORIGEN:-https://codeload.github.com/jlcampana/gnome.nautilus.sidebar-icons/tar.gz/refs/heads/main}"

DIRECTORIO=""
if [ -n "${BASH_SOURCE[0]:-}" ] && [ -f "${BASH_SOURCE[0]}" ]; then
    DIRECTORIO=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
fi

if [ -n "$DIRECTORIO" ] && [ -f "$DIRECTORIO/src/sidebar-icons.c" ]; then
    cd "$DIRECTORIO"
else
    temporal=$(mktemp -d)
    trap 'rm -rf "$temporal"' EXIT
    echo "Descargando el código…"
    curl -fsSL --retry 3 "$ORIGEN" | tar -xz -C "$temporal" --strip-components=1
    cd "$temporal"
fi

for herramienta in make gcc pkg-config; do
    command -v "$herramienta" >/dev/null || {
        echo "Falta $herramienta. En Fedora: sudo dnf install gcc make pkgconf-pkg-config gtk4-devel" >&2
        echo "En Ubuntu/Debian: sudo apt install build-essential pkg-config libgtk-4-dev" >&2
        exit 1
    }
done
pkg-config --exists gtk4 || {
    echo "Faltan las cabeceras de GTK 4 (gtk4-devel en Fedora, libgtk-4-dev en Ubuntu)." >&2
    exit 1
}

if [ "$(id -u)" -eq 0 ]; then
    SUDO=""
else
    SUDO="sudo"
fi

EXT_DIR=""
for candidate in /usr/lib64/nautilus/extensions-4 /usr/lib/*/nautilus/extensions-4 /usr/lib/nautilus/extensions-4; do
    if [ -d "$candidate" ]; then
        EXT_DIR="$candidate"
        break
    fi
done

if [ -z "$EXT_DIR" ]; then
    echo "No encuentro el directorio de extensiones de Nautilus." >&2
    exit 1
fi

make

$SUDO install -Dm755 build/libnautilus-sidebar-icons.so \
    "$EXT_DIR/libnautilus-sidebar-icons.so"
$SUDO restorecon -F "$EXT_DIR/libnautilus-sidebar-icons.so" 2>/dev/null || true

nautilus -q 2>/dev/null || true

echo
echo "Instalado en $EXT_DIR/libnautilus-sidebar-icons.so"
echo "Abre Nautilus, clic derecho en una carpeta -> «Icono del panel lateral…»"
