/*
 * Test de humo para nautilus-sidebar-icons.
 *
 * Registra tipos falsos llamados "NautilusSidebar" y "NautilusSidebarRow" con
 * las mismas propiedades que usa la extensión, comprueba que el aplicador pone
 * y restaura el icono, y construye el diálogo selector (se abre y se cierra
 * solo). Necesita una sesión gráfica.
 *
 *   make test
 */

#include <gtk/gtk.h>

#include "sidebar-icons.c"

typedef struct { GtkWidget parent_instance; char *uri; GIcon *icon; } FakeRow;
typedef struct { GtkWidgetClass parent_class; } FakeRowClass;
typedef struct { GtkWidget parent_instance; } FakeSidebar;
typedef struct { GtkWidgetClass parent_class; } FakeSidebarClass;

static GType row_type, sidebar_type;
static int failures = 0;

/* Copia del vtable de NautilusFileInfo (solo para el test). */
typedef struct
{
    GTypeInterface g_iface;
    gboolean (*is_gone) (gpointer);
    char *(*get_name) (gpointer);
    char *(*get_uri) (gpointer);
    char *(*get_parent_uri) (gpointer);
    char *(*get_uri_scheme) (gpointer);
    char *(*get_mime_type) (gpointer);
    gboolean (*is_mime_type) (gpointer, const char *);
    gboolean (*is_directory) (gpointer);
    void (*add_emblem) (gpointer, const char *);
    char *(*get_string_attribute) (gpointer, const char *);
    void (*add_string_attribute) (gpointer, const char *, const char *);
    void (*invalidate_extension_info) (gpointer);
    char *(*get_activation_uri) (gpointer);
    GFileType (*get_file_type) (gpointer);
    GFile *(*get_location) (gpointer);
    GFile *(*get_parent_location) (gpointer);
    gpointer (*get_parent_info) (gpointer);
    GMount *(*get_mount) (gpointer);
    gboolean (*can_write) (gpointer);
} FakeFileInfoInterface;

typedef struct { GObject parent_instance; GFile *location; } FakeFileInfo;
typedef struct { GObjectClass parent_class; } FakeFileInfoClass;

static gboolean fake_is_directory (gpointer self) { return TRUE; }
static GFile *fake_get_location (gpointer self) { return g_object_ref (((FakeFileInfo *) self)->location); }

static void
file_info_iface_init (gpointer iface, gpointer data)
{
    FakeFileInfoInterface *i = iface;
    i->is_directory = fake_is_directory;
    i->get_location = fake_get_location;
}

static void
fake_file_info_class_init (gpointer k, gpointer d) { }
static void fake_file_info_init (GTypeInstance *i, gpointer k) { }

static GType
register_fake_file_info (void)
{
    GTypeInfo info = { .class_size = sizeof (FakeFileInfoClass),
                       .class_init = fake_file_info_class_init,
                       .instance_size = sizeof (FakeFileInfo),
                       .instance_init = fake_file_info_init };
    static const GInterfaceInfo iface = { .interface_init = file_info_iface_init };
    GType type = g_type_register_static (G_TYPE_OBJECT, "FakeNautilusFileInfo", &info, 0);

    g_type_add_interface_static (type, nautilus_file_info_get_type (), &iface);
    return type;
}

static void
row_set (GObject *o, guint id, const GValue *v, GParamSpec *p)
{
    FakeRow *r = (FakeRow *) o;
    if (id == 100) { g_free (r->uri); r->uri = g_value_dup_string (v); }
    else if (id == 101) g_set_object (&r->icon, g_value_get_object (v));
}

static void
row_get (GObject *o, guint id, GValue *v, GParamSpec *p)
{
    FakeRow *r = (FakeRow *) o;
    if (id == 100) g_value_set_string (v, r->uri);
    else if (id == 101) g_value_set_object (v, r->icon);
}

static void
row_class_init (gpointer k, gpointer d)
{
    GObjectClass *oc = G_OBJECT_CLASS (k);
    oc->set_property = row_set;
    oc->get_property = row_get;
    g_object_class_install_property (oc, 100,
        g_param_spec_string ("uri", NULL, NULL, NULL, G_PARAM_READWRITE));
    g_object_class_install_property (oc, 101,
        g_param_spec_object ("start-icon", NULL, NULL, G_TYPE_ICON, G_PARAM_READWRITE));
}

static void row_init (GTypeInstance *i, gpointer k) { }
static void sidebar_class_init (gpointer k, gpointer d) { }
static void sidebar_init (GTypeInstance *i, gpointer k) { }

static void
register_fakes (void)
{
    GTypeInfo ri = { .class_size = sizeof (FakeRowClass), .class_init = row_class_init,
                     .instance_size = sizeof (FakeRow), .instance_init = row_init };
    GTypeInfo si = { .class_size = sizeof (FakeSidebarClass), .class_init = sidebar_class_init,
                     .instance_size = sizeof (FakeSidebar), .instance_init = sidebar_init };
    row_type = g_type_register_static (GTK_TYPE_WIDGET, "NautilusSidebarRow", &ri, 0);
    sidebar_type = g_type_register_static (GTK_TYPE_WIDGET, "NautilusSidebar", &si, 0);
}

static char *
row_icon (GtkWidget *row)
{
    GIcon *icon = NULL;
    char *s = NULL;
    g_object_get (row, "start-icon", &icon, NULL);
    if (icon != NULL)
        s = g_icon_to_string (icon);
    g_clear_object (&icon);
    return s;
}

static void
check (const char *what, const char *expected, const char *actual)
{
    gboolean ok = g_strcmp0 (expected, actual) == 0;
    g_print ("%s %s: esperado %s, obtenido %s\n",
             ok ? "OK  " : "FALLO", what,
             expected ? expected : "(null)", actual ? actual : "(null)");
    if (!ok)
        failures++;
}



int
main (void)
{
    gtk_init ();
    register_fakes ();

    GtkApplication *app = gtk_application_new ("test.sidebar.icons", G_APPLICATION_NON_UNIQUE);
    g_application_set_default (G_APPLICATION (app));
    g_application_register (G_APPLICATION (app), NULL, NULL);

    value_cache = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
    originals = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, icon_unref);

    GtkWidget *win = gtk_window_new ();
    GtkWidget *sidebar = g_object_new (sidebar_type, NULL);
    GtkWidget *row1 = g_object_new (row_type, "uri", "file:///tmp/sbtest1", NULL);
    GtkWidget *row2 = g_object_new (row_type, "uri", "file:///tmp/sbtest2", NULL);

    /* Nautilus siempre da a la fila un icono por defecto. */
    g_object_set (row1, "start-icon", g_themed_icon_new ("folder-symbolic"), NULL);

    gtk_window_set_child (GTK_WINDOW (win), sidebar);
    gtk_widget_set_parent (row1, sidebar);
    gtk_widget_set_parent (row2, sidebar);
    gtk_application_add_window (app, GTK_WINDOW (win));

    g_mkdir_with_parents ("/tmp/sbtest1", 0700);
    g_mkdir_with_parents ("/tmp/sbtest2", 0700);

    GFile *file = g_file_new_for_path ("/tmp/sbtest1");
    g_file_set_attribute_string (file, "metadata::sidebar-icon", "folder-pictures-symbolic",
                                 G_FILE_QUERY_INFO_NONE, NULL, NULL);

    apply_all (NULL);
    char *icon1 = row_icon (row1);
    char *icon2 = row_icon (row2);
    check ("fila con icono", "folder-pictures-symbolic", icon1);
    check ("fila sin icono", NULL, icon2);
    g_free (icon1);
    g_free (icon2);

    g_file_set_attribute (file, "metadata::sidebar-icon", G_FILE_ATTRIBUTE_TYPE_INVALID, NULL,
                          G_FILE_QUERY_INFO_NONE, NULL, NULL);
    for (int i = 0; i < CACHE_TICKS; i++)
        apply_all (NULL);

    icon1 = row_icon (row1);
    check ("restaurar predeterminado", "folder-symbolic", icon1);
    g_free (icon1);

    /* Menú contextual: debe devolver un ítem para una carpeta. */
    GType fi_type = register_fake_file_info ();
    FakeFileInfo *fi = g_object_new (fi_type, NULL);
    fi->location = g_file_new_for_path ("/tmp/sbtest1");

    GList *files = g_list_prepend (NULL, fi);
    GList *items = provider_get_file_items (NULL, files);
    check ("ítem de menú (carpeta)", "1", items ? "1" : "0");
    if (items != NULL)
    {
        char *label = NULL;
        g_object_get (items->data, "label", &label, NULL);
        check ("etiqueta del ítem", "Icono del panel lateral…", label);
        g_free (label);
        g_object_unref (items->data);
        g_list_free (items);
    }

    GList *background = provider_get_background_items (NULL, (NautilusFileInfo *) fi);
    check ("ítem de menú (fondo)", "1", background ? "1" : "0");
    if (background != NULL)
    {
        g_object_unref (background->data);
        g_list_free (background);
    }
    g_list_free (files);
    g_object_unref (fi);

    /* El diálogo debe construirse sin avisos ni crashes. */
    GtkWidget *picker = build_picker (file);
    g_print ("%s diálogo construido\n", picker != NULL ? "OK  " : "FALLO");
    if (picker == NULL)
        failures++;
    else
        gtk_window_destroy (GTK_WINDOW (picker));

    gtk_widget_unparent (row1);
    gtk_widget_unparent (row2);
    gtk_window_destroy (GTK_WINDOW (win));

    g_print ("\n%s (%d fallos)\n", failures == 0 ? "TODO OK" : "HAY FALLOS", failures);
    return failures == 0 ? 0 : 1;
}
