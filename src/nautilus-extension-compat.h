/*
 * Minimal ABI declarations for libnautilus-extension 4.x.
 *
 * We only need the menu provider interface, the menu item constructor and a
 * couple of NautilusFileInfo accessors. Declaring them here keeps the build
 * free of libnautilus-extension-devel; the symbols are resolved at load time
 * from /usr/lib64/libnautilus-extension.so.4 (same soname Nautilus uses).
 */

#pragma once

#include <gio/gio.h>
#include <glib-object.h>

typedef struct _NautilusFileInfo   NautilusFileInfo;
typedef struct _NautilusMenu       NautilusMenu;
typedef struct _NautilusMenuItem   NautilusMenuItem;
typedef struct _NautilusMenuProvider NautilusMenuProvider;

GType nautilus_menu_provider_get_type (void);
GType nautilus_menu_get_type          (void);
GType nautilus_menu_item_get_type     (void);
GType nautilus_file_info_get_type     (void);

typedef struct
{
    GTypeInterface g_iface;

    GList *(*get_file_items)       (NautilusMenuProvider *provider,
                                    GList                *files);
    GList *(*get_background_items) (NautilusMenuProvider *provider,
                                    NautilusFileInfo     *current_folder);
} NautilusMenuProviderInterface;

NautilusMenuItem *nautilus_menu_item_new (const char *name,
                                          const char *label,
                                          const char *tip,
                                          const char *icon);

GFile    *nautilus_file_info_get_location  (NautilusFileInfo *file_info);
char     *nautilus_file_info_get_name      (NautilusFileInfo *file_info);
gboolean  nautilus_file_info_is_directory  (NautilusFileInfo *file_info);
