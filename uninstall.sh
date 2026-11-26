#!/usr/bin/env bash
# Desinstala la extensión.
#
#   ./uninstall.sh            solo quita el .so
#   ./uninstall.sh --purge    además borra los metadatos y las imágenes copiadas
set -euo pipefail

if [ "$(id -u)" -eq 0 ]; then
    SUDO=""
else
    SUDO="sudo"
fi

for candidate in /usr/lib64/nautilus/extensions-4 /usr/lib/*/nautilus/extensions-4 /usr/lib/nautilus/extensions-4; do
    if [ -f "$candidate/libnautilus-sidebar-icons.so" ]; then
        $SUDO rm -f "$candidate/libnautilus-sidebar-icons.so"
        echo "Borrado $candidate/libnautilus-sidebar-icons.so"
    fi
done

nautilus -q 2>/dev/null || true

if [ "${1:-}" = "--purge" ]; then
    echo "Borrando metadatos de los marcadores…"
    bookmarks="$HOME/.config/gtk-3.0/bookmarks"
    if [ -f "$bookmarks" ]; then
        while IFS= read -r line; do
            uri="${line%% *}"
            [ -n "$uri" ] || continue
            gio set -t unset "$uri" metadata::sidebar-icon 2>/dev/null || true
        done < "$bookmarks"
    fi

    images="$HOME/.local/share/nautilus-sidebar-icons"
    if [ -d "$images" ]; then
        rm -rf "$images"
        echo "Borradas las imágenes de $images"
    fi
fi

echo "Hecho. El panel vuelve a los iconos genéricos."
