/*
 * nautilus-sidebar-icons
 *
 * Lets you pick the icon shown for a bookmark in the Nautilus sidebar.
 *
 * Two parts:
 *   1. A menu item ("Icono del panel lateral…") that opens a picker dialog.
 *      The choice is stored in the folder's GVfs metadata under
 *      metadata::sidebar-icon (a themed icon name or a file:// URI).
 *   2. A light timer that walks the sidebar rows and applies that metadata to
 *      the row's "start-icon" property. Nautilus 51 always draws bookmark rows
 *      with the generic folder-symbolic icon and ignores metadata::custom-icon,
 *      so this is the only way to do it without patching Nautilus.
 *
 * This pokes at private widgets (NautilusSidebarRow); it may break with any
 * Nautilus update. See README.md.
 */

#include <gtk/gtk.h>
#include <glib/gstdio.h>

#include "nautilus-extension-compat.h"

#define META_KEY            "metadata::sidebar-icon"
#define APPLY_INTERVAL_MS   1000
#define CACHE_TICKS         5      /* re-read metadata every 5 s */
#define IMAGE_STORE_SUBDIR  "nautilus-sidebar-icons"

/* ------------------------------------------------------------------------- */
/* Sidebar rows                                                              */
/* ------------------------------------------------------------------------- */

static void
icon_unref (gpointer data)
{
    if (data != NULL)
        g_object_unref (data);
}

static GHashTable *value_cache = NULL;   /* uri -> char* (metadata value)    */
static GHashTable *originals   = NULL;   /* uri -> GIcon* (icon before us)   */
static guint       tick_count  = 0;
static guint       apply_source_id = 0;

static GIcon *
icon_from_value (const char *value)
{
    if (value == NULL || *value == '\0')
        return NULL;

    if (g_str_has_prefix (value, "file://"))
        return g_file_icon_new (g_file_new_for_uri (value));

    if (g_path_is_absolute (value))
        return g_file_icon_new (g_file_new_for_path (value));

    return g_themed_icon_new (value);
}

static const char *
metadata_value (const char *uri)
{
    if (g_hash_table_contains (value_cache, uri))
        return g_hash_table_lookup (value_cache, uri);

    g_autoptr (GFile) file = g_file_new_for_uri (uri);
    g_autoptr (GFileInfo) info =
        g_file_query_info (file, META_KEY, G_FILE_QUERY_INFO_NONE, NULL, NULL);

    const char *value = NULL;
    if (info != NULL)
        value = g_file_info_get_attribute_string (info, META_KEY);

    g_hash_table_insert (value_cache, g_strdup (uri), g_strdup (value));

    /* Return the copy owned by the cache: `value` dies with `info`. */
    return g_hash_table_lookup (value_cache, uri);
}

static void
apply_row (GtkWidget *row)
{
    g_autofree char *uri = NULL;
    g_object_get (row, "uri", &uri, NULL);
    if (uri == NULL)
        return;

    const char *value = metadata_value (uri);
    g_autoptr (GIcon) icon = icon_from_value (value);
    g_autoptr (GIcon) current = NULL;
    g_object_get (row, "start-icon", &current, NULL);

    if (icon != NULL)
    {
        if (!g_icon_equal (current, icon))
        {
            /* Remember what the row had, to be able to restore it later. */
            if (!g_hash_table_contains (originals, uri))
                g_hash_table_insert (originals, g_strdup (uri),
                                     current != NULL ? g_object_ref (current) : NULL);

            g_object_set (row, "start-icon", icon, NULL);
            g_debug ("sidebar-icons: %s -> %s", uri, value);
        }
    }
    else if (g_hash_table_contains (originals, uri))
    {
        GIcon *original = g_hash_table_lookup (originals, uri);
        g_object_set (row, "start-icon", original, NULL);
        g_hash_table_remove (originals, uri);
    }
}

static void
apply_in_sidebar (GtkWidget *widget)
{
    if (g_strcmp0 (G_OBJECT_TYPE_NAME (widget), "NautilusSidebarRow") == 0)
    {
        apply_row (widget);
        return;
    }

    g_autoptr (GListModel) children = gtk_widget_observe_children (widget);
    for (guint i = 0; i < g_list_model_get_n_items (children); i++)
    {
        g_autoptr (GObject) child = g_list_model_get_item (children, i);
        if (child != NULL)
            apply_in_sidebar (GTK_WIDGET (child));
    }
}

static GtkWidget *
find_sidebar (GtkWidget *widget)
{
    if (g_strcmp0 (G_OBJECT_TYPE_NAME (widget), "NautilusSidebar") == 0)
        return widget;

    g_autoptr (GListModel) children = gtk_widget_observe_children (widget);
    for (guint i = 0; i < g_list_model_get_n_items (children); i++)
    {
        g_autoptr (GObject) child = g_list_model_get_item (children, i);
        if (child == NULL)
            continue;

        GtkWidget *found = find_sidebar (GTK_WIDGET (child));
        if (found != NULL)
            return found;
    }

    return NULL;
}

static gboolean
apply_all (gpointer data)
{
    GApplication *application = g_application_get_default ();

    if (++tick_count % CACHE_TICKS == 0)
        g_hash_table_remove_all (value_cache);

    if (application != NULL && GTK_IS_APPLICATION (application))
    {
        for (GList *l = gtk_application_get_windows (GTK_APPLICATION (application));
             l != NULL; l = l->next)
        {
            GtkWidget *sidebar = find_sidebar (GTK_WIDGET (l->data));
            if (sidebar != NULL)
                apply_in_sidebar (sidebar);
        }
    }

    return G_SOURCE_CONTINUE;
}

/* ------------------------------------------------------------------------- */
/* Storing choices                                                           */
/* ------------------------------------------------------------------------- */

static char *
store_image (GFile *source)
{
    g_autofree char *basename = g_file_get_basename (source);
    g_autofree char *uri = g_file_get_uri (source);
    g_autofree char *checksum =
        g_compute_checksum_for_string (G_CHECKSUM_SHA1, uri, -1);
    const char *extension = strrchr (basename, '.');
    g_autofree char *dir = g_build_filename (g_get_user_data_dir (),
                                             IMAGE_STORE_SUBDIR, NULL);
    g_autofree char *name = g_strdup_printf ("%s%s",
                                             checksum,
                                             (extension != NULL) ? extension : ".png");
    g_autofree char *dest_path = g_build_filename (dir, name, NULL);
    g_autoptr (GFile) dest = g_file_new_for_path (dest_path);

    if (g_mkdir_with_parents (dir, 0700) != 0)
        return NULL;

    if (!g_file_copy (source, dest, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, NULL))
        return NULL;

    return g_file_get_uri (dest);
}

static void
set_value (GFile  *file,
           const char *value)
{
    if (value != NULL)
    {
        g_file_set_attribute_string (file, META_KEY, value,
                                     G_FILE_QUERY_INFO_NONE, NULL, NULL);
    }
    else
    {
        g_file_set_attribute (file, META_KEY, G_FILE_ATTRIBUTE_TYPE_INVALID,
                              NULL, G_FILE_QUERY_INFO_NONE, NULL, NULL);
    }

    g_hash_table_remove_all (value_cache);
    apply_all (NULL);
}

/* ------------------------------------------------------------------------- */
/* Picker dialog                                                             */
/* ------------------------------------------------------------------------- */

static const char *const ICON_NAMES[] = {
    "folder-symbolic",
    "folder-documents-symbolic",
    "folder-download-symbolic",
    "folder-music-symbolic",
    "folder-pictures-symbolic",
    "folder-projects-symbolic",
    "folder-publicshare-symbolic",
    "folder-templates-symbolic",
    "folder-videos-symbolic",
    "folder-remote-symbolic",
    "user-home-symbolic",
    "user-desktop-symbolic",
    "drive-harddisk-symbolic",
    "drive-removable-media-symbolic",
    "network-workgroup-symbolic",
    "starred-symbolic",
    "non-starred-symbolic",
    "emblem-favorite-symbolic",
    "document-open-recent-symbolic",
    "image-x-generic-symbolic",
    "video-x-generic-symbolic",
    "audio-x-generic-symbolic",
    "text-x-generic-symbolic",
    "application-x-executable-symbolic",
    "package-x-generic-symbolic",
    "system-file-manager-symbolic",
    "utilities-terminal-symbolic",
    "web-browser-symbolic",
    NULL
};

typedef struct
{
    gint        refcount;
    GtkWidget  *window;
    GtkWidget  *preview;
    GtkWidget  *flow;
    GFile      *file;
    char       *uri;
    GPtrArray  *buttons;   /* GtkToggleButton* */
    gboolean    updating;
} Picker;

static void picker_unref (Picker *picker);

static Picker *
picker_ref (Picker *picker)
{
    picker->refcount++;
    return picker;
}

static void
picker_unref (Picker *picker)
{
    if (--picker->refcount > 0)
        return;

    g_clear_pointer (&picker->buttons, g_ptr_array_unref);
    g_clear_object (&picker->file);
    g_free (picker->uri);
    g_free (picker);
}

static void
update_preview (Picker *picker)
{
    const char *value = metadata_value (picker->uri);
    g_autoptr (GIcon) icon = icon_from_value (value);

    if (icon != NULL)
        gtk_image_set_from_gicon (GTK_IMAGE (picker->preview), icon);
    else
        gtk_image_set_from_icon_name (GTK_IMAGE (picker->preview), "folder-symbolic");

    picker->updating = TRUE;
    for (guint i = 0; i < picker->buttons->len; i++)
    {
        GtkToggleButton *button = g_ptr_array_index (picker->buttons, i);
        const char *name = g_object_get_data (G_OBJECT (button), "icon-name");
        gtk_toggle_button_set_active (button, g_strcmp0 (name, value) == 0);
    }
    picker->updating = FALSE;
}

static void
choose_value (Picker     *picker,
              const char *value)
{
    set_value (picker->file, value);

    if (picker->window != NULL)
        update_preview (picker);
}

static void
on_button_toggled (GtkToggleButton *button,
                   gpointer         user_data)
{
    Picker *picker = user_data;

    if (picker->updating || !gtk_toggle_button_get_active (button))
        return;

    choose_value (picker, g_object_get_data (G_OBJECT (button), "icon-name"));
}

static void
on_default_clicked (GtkButton *button,
                    gpointer   user_data)
{
    choose_value ((Picker *) user_data, NULL);
}

static void
on_image_chosen (GObject      *source,
                 GAsyncResult *result,
                 gpointer      user_data)
{
    Picker *picker = user_data;
    g_autoptr (GError) error = NULL;
    g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source),
                                                          result, &error);

    if (file != NULL)
    {
        g_autofree char *stored = store_image (file);
        if (stored != NULL)
            choose_value (picker, stored);
    }

    g_object_unref (source);
    picker_unref (picker);
}

static void
on_pick_image_clicked (GtkButton *button,
                       gpointer   user_data)
{
    Picker *picker = user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new ();
    g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
    GtkFileFilter *filter = gtk_file_filter_new ();

    if (picker->window == NULL)
    {
        g_object_unref (dialog);
        return;
    }

    gtk_file_filter_set_name (filter, "Imágenes");
    gtk_file_filter_add_mime_type (filter, "image/png");
    gtk_file_filter_add_mime_type (filter, "image/svg+xml");
    gtk_file_filter_add_mime_type (filter, "image/jpeg");
    gtk_file_filter_add_mime_type (filter, "image/webp");
    g_list_store_append (filters, filter);
    g_object_unref (filter);

    gtk_file_dialog_set_title (dialog, "Elegir imagen para el icono");
    gtk_file_dialog_set_filters (dialog, G_LIST_MODEL (filters));

    picker_ref (picker);
    gtk_file_dialog_open (dialog, GTK_WINDOW (picker->window), NULL,
                          on_image_chosen, picker);
}

static void
on_window_destroy (GtkWidget *widget,
                   gpointer   user_data)
{
    Picker *picker = user_data;

    picker->window = NULL;
    picker->preview = NULL;
    picker->flow = NULL;
    g_ptr_array_set_size (picker->buttons, 0);

    picker_unref (picker);
}

static GtkWidget *
build_picker (GFile *file)
{
    g_autofree char *uri = g_file_get_uri (file);
    g_autofree char *name = g_file_get_basename (file);
    GtkIconTheme *theme = gtk_icon_theme_get_for_display (gdk_display_get_default ());
    GtkWidget *header, *box, *scrolled, *actions, *default_button, *image_button;
    GApplication *default_application = g_application_get_default ();
    GtkApplication *application = GTK_IS_APPLICATION (default_application)
                                  ? GTK_APPLICATION (default_application) : NULL;
    Picker *picker = g_new0 (Picker, 1);

    picker->refcount = 1;
    picker->file = g_object_ref (file);
    picker->uri = g_strdup (uri);
    picker->buttons = g_ptr_array_new ();

    picker->window = gtk_window_new ();
    gtk_window_set_title (GTK_WINDOW (picker->window), "Icono del panel lateral");
    gtk_window_set_default_size (GTK_WINDOW (picker->window), 520, 520);
    gtk_window_set_modal (GTK_WINDOW (picker->window), TRUE);
    gtk_window_set_destroy_with_parent (GTK_WINDOW (picker->window), TRUE);

    if (application != NULL)
    {
        GtkWindow *parent = gtk_application_get_active_window (application);
        if (parent != NULL)
            gtk_window_set_transient_for (GTK_WINDOW (picker->window), parent);
    }

    header = gtk_header_bar_new ();
    gtk_header_bar_set_title_widget (GTK_HEADER_BAR (header),
                                     gtk_label_new (name));
    gtk_window_set_titlebar (GTK_WINDOW (picker->window), header);

    box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start (box, 12);
    gtk_widget_set_margin_end (box, 12);
    gtk_widget_set_margin_top (box, 12);
    gtk_widget_set_margin_bottom (box, 12);

    picker->preview = gtk_image_new_from_icon_name ("folder-symbolic");
    gtk_image_set_pixel_size (GTK_IMAGE (picker->preview), 64);
    gtk_widget_set_halign (picker->preview, GTK_ALIGN_CENTER);
    gtk_box_append (GTK_BOX (box), picker->preview);

    picker->flow = gtk_flow_box_new ();
    gtk_flow_box_set_selection_mode (GTK_FLOW_BOX (picker->flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous (GTK_FLOW_BOX (picker->flow), TRUE);
    gtk_flow_box_set_column_spacing (GTK_FLOW_BOX (picker->flow), 6);
    gtk_flow_box_set_row_spacing (GTK_FLOW_BOX (picker->flow), 6);
    gtk_flow_box_set_min_children_per_line (GTK_FLOW_BOX (picker->flow), 6);
    gtk_flow_box_set_max_children_per_line (GTK_FLOW_BOX (picker->flow), 10);

    for (guint i = 0; ICON_NAMES[i] != NULL; i++)
    {
        GtkWidget *button, *image;

        if (theme == NULL || !gtk_icon_theme_has_icon (theme, ICON_NAMES[i]))
            continue;

        button = gtk_toggle_button_new ();
        gtk_widget_set_tooltip_text (button, ICON_NAMES[i]);
        gtk_widget_set_size_request (button, 44, 44);

        image = gtk_image_new_from_icon_name (ICON_NAMES[i]);
        gtk_image_set_pixel_size (GTK_IMAGE (image), 24);
        gtk_button_set_child (GTK_BUTTON (button), image);

        g_object_set_data (G_OBJECT (button), "icon-name", (gpointer) ICON_NAMES[i]);
        g_signal_connect (button, "toggled", G_CALLBACK (on_button_toggled), picker);

        g_ptr_array_add (picker->buttons, button);
        gtk_flow_box_append (GTK_FLOW_BOX (picker->flow), button);
    }

    scrolled = gtk_scrolled_window_new ();
    gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled),
                                    GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand (scrolled, TRUE);
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), picker->flow);
    gtk_box_append (GTK_BOX (box), scrolled);

    actions = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign (actions, GTK_ALIGN_END);

    default_button = gtk_button_new_with_label ("Predeterminado");
    g_signal_connect (default_button, "clicked",
                      G_CALLBACK (on_default_clicked), picker);
    gtk_box_append (GTK_BOX (actions), default_button);

    image_button = gtk_button_new_with_label ("Cargar imagen…");
    gtk_widget_add_css_class (image_button, "suggested-action");
    g_signal_connect (image_button, "clicked",
                      G_CALLBACK (on_pick_image_clicked), picker);
    gtk_box_append (GTK_BOX (actions), image_button);

    gtk_box_append (GTK_BOX (box), actions);
    gtk_window_set_child (GTK_WINDOW (picker->window), box);

    g_signal_connect (picker->window, "destroy",
                      G_CALLBACK (on_window_destroy), picker);

    update_preview (picker);

    return picker->window;
}

static void
open_picker (GFile *file)
{
    gtk_window_present (GTK_WINDOW (build_picker (file)));
}

/* ------------------------------------------------------------------------- */
/* Extension plumbing                                                        */
/* ------------------------------------------------------------------------- */

typedef struct
{
    GObject parent_instance;
} SidebarIconsProvider;

typedef struct
{
    GObjectClass parent_class;
} SidebarIconsProviderClass;

static GType provider_type = 0;

static void
on_menu_item_activate (NautilusMenuItem *item,
                       gpointer          user_data)
{
    /* user_data is owned by the signal closure, do not unref it here. */
    GFile *file = user_data;
    open_picker (file);
}

static void
unref_closure_data (gpointer  data,
                    GClosure *closure)
{
    g_object_unref (data);
}

static GList *
create_item (GFile *location)
{
    NautilusMenuItem *item;

    if (location == NULL || !g_file_is_native (location))
        return NULL;

    item = nautilus_menu_item_new ("SidebarIcons::set-icon",
                                   "Icono del panel lateral…",
                                   "Elegir el icono que muestra este atajo en el panel lateral",
                                   "emblem-favorite-symbolic");
    g_signal_connect_data (item, "activate",
                           G_CALLBACK (on_menu_item_activate),
                           g_object_ref (location),
                           unref_closure_data, 0);

    return g_list_prepend (NULL, item);
}

static GList *
provider_get_file_items (NautilusMenuProvider *provider,
                         GList                *files)
{
    g_autoptr (GFile) location = NULL;

    if (g_list_length (files) != 1)
        return NULL;

    if (!nautilus_file_info_is_directory (files->data))
        return NULL;

    location = nautilus_file_info_get_location (files->data);
    return create_item (location);
}

static GList *
provider_get_background_items (NautilusMenuProvider *provider,
                               NautilusFileInfo     *current_folder)
{
    g_autoptr (GFile) location = NULL;

    if (current_folder == NULL)
        return NULL;

    location = nautilus_file_info_get_location (current_folder);
    return create_item (location);
}

static void
menu_provider_iface_init (NautilusMenuProviderInterface *iface,
                          gpointer                       data)
{
    iface->get_file_items = provider_get_file_items;
    iface->get_background_items = provider_get_background_items;
}

static void
provider_class_init (gpointer klass,
                     gpointer data)
{
}

static void
provider_init (GTypeInstance *instance,
               gpointer       klass)
{
}

void
nautilus_module_initialize (GTypeModule *module)
{
    static const GTypeInfo info = {
        .class_size = sizeof (SidebarIconsProviderClass),
        .class_init = provider_class_init,
        .instance_size = sizeof (SidebarIconsProvider),
        .instance_init = provider_init,
    };
    static const GInterfaceInfo iface_info = {
        .interface_init = (GInterfaceInitFunc) menu_provider_iface_init,
    };

    provider_type = g_type_module_register_type (module, G_TYPE_OBJECT,
                                                 "SidebarIconsProvider",
                                                 &info, 0);
    g_type_module_add_interface (module, provider_type,
                                 nautilus_menu_provider_get_type (),
                                 &iface_info);

    if (value_cache == NULL)
        value_cache = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
    if (originals == NULL)
        originals = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, icon_unref);

    apply_source_id = g_timeout_add (APPLY_INTERVAL_MS, apply_all, NULL);
}

void
nautilus_module_shutdown (void)
{
    if (apply_source_id != 0)
        g_clear_handle_id (&apply_source_id, g_source_remove);

    g_clear_pointer (&value_cache, g_hash_table_unref);
    g_clear_pointer (&originals, g_hash_table_unref);
}

void
nautilus_module_list_types (const GType **types,
                            int          *num_types)
{
    static GType type_list[1];

    type_list[0] = provider_type;
    *types = type_list;
    *num_types = 1;
}
