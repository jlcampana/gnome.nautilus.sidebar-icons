#!/usr/bin/env bash
# Instala la extensión en el directorio de extensiones de Nautilus.
set -euo pipefail

cd "$(dirname "$0")"

if [ "$(id -u)" -eq 0 ]; then
    SUDO=""
else
    SUDO="sudo"
fi

EXT_DIR=""
for candidate in /usr/lib64/nautilus/extensions-4 /usr/lib/nautilus/extensions-4; do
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
