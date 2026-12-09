/* SPDX-License-Identifier: Apache-2.0
 *
 * libnm VPN editor plugin for Outline: libnm-vpn-plugin-outline.so, named in
 * the [libnm] section of nm-outline-service.name.
 *
 * It has no GTK dependency, so nmcli can use it too (connection import and
 * export). The editor itself is in a separate library, built for GTK3 and
 * GTK4; get_editor() loads the one matching the GTK the process has loaded,
 * from the directory this library is in. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <string.h>

#include <NetworkManager.h>

#include "nm-outline-service.h"
#include "outline-utils.h"

#define OUTLINE_EXPORT __attribute__((visibility("default")))

#define EDITOR_GTK3 "libnm-vpn-plugin-outline-editor.so"
#define EDITOR_GTK4 "libnm-gtk4-vpn-plugin-outline-editor.so"
#define EDITOR_FACTORY "nm_vpn_editor_factory_outline"

/* Files larger than this are not access keys. */
#define MAX_KEY_FILE 65536

enum {
    PROP_0,
    PROP_NAME,
    PROP_DESC,
    PROP_SERVICE,
};

#define OUTLINE_TYPE_EDITOR_PLUGIN (outline_editor_plugin_get_type())
G_DECLARE_FINAL_TYPE(OutlineEditorPlugin, outline_editor_plugin, OUTLINE, EDITOR_PLUGIN, GObject)

struct _OutlineEditorPlugin {
    GObject parent;
};

static void outline_editor_plugin_interface_init(NMVpnEditorPluginInterface *iface);

G_DEFINE_TYPE_WITH_CODE(OutlineEditorPlugin, outline_editor_plugin, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(NM_TYPE_VPN_EDITOR_PLUGIN, outline_editor_plugin_interface_init))

typedef NMVpnEditor *(*EditorFactory)(NMVpnEditorPlugin *plugin, NMConnection *connection, GError **error);

/* The editor library for the GTK loaded in this process, next to this one. */
static char *editor_path(void)
{
    gboolean gtk3 = dlsym(RTLD_DEFAULT, "gtk_container_add") != NULL;
    const char *name = gtk3 ? EDITOR_GTK3 : EDITOR_GTK4;
    Dl_info info;
    if (dladdr((void *)editor_path, &info) && info.dli_fname && strchr(info.dli_fname, '/')) {
        g_autofree char *dir = g_path_get_dirname(info.dli_fname);
        return g_build_filename(dir, name, NULL);
    }
    return g_strdup(name);
}

static NMVpnEditor *get_editor(NMVpnEditorPlugin *plugin, NMConnection *connection, GError **error)
{
    static EditorFactory factory;
    if (!factory) {
        g_autofree char *path = editor_path();
        void *lib = dlopen(path, RTLD_LAZY | RTLD_LOCAL);
        if (!lib) {
            g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_FAILED,
                        "Can't load the Outline VPN editor %s: %s (is network-manager-outline-gnome installed?)",
                        path, dlerror());
            return NULL;
        }
        factory = (EditorFactory)dlsym(lib, EDITOR_FACTORY);
        if (!factory) {
            g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_FAILED,
                        "%s has no %s", path, EDITOR_FACTORY);
            dlclose(lib);
            return NULL;
        }
        /* Stays loaded: the editor's GTypes are registered once per process. */
    }
    return factory(plugin, connection, error);
}

static NMVpnEditorPluginCapability get_capabilities(NMVpnEditorPlugin *plugin)
{
    return NM_VPN_EDITOR_PLUGIN_CAPABILITY_IMPORT | NM_VPN_EDITOR_PLUGIN_CAPABILITY_EXPORT;
}

static NMConnection *import_from_file(NMVpnEditorPlugin *plugin, const char *path, GError **error)
{
    g_autofree char *contents = NULL;
    gsize length = 0;
    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_autoptr(GFileInfo) info = g_file_query_info(file, G_FILE_ATTRIBUTE_STANDARD_SIZE, 0, NULL, error);
    if (!info)
        return NULL;
    if (g_file_info_get_size(info) > MAX_KEY_FILE) {
        g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_FAILED,
                    "%s is too large for an Outline access key file", path);
        return NULL;
    }
    if (!g_file_get_contents(path, &contents, &length, error))
        return NULL;

    g_autofree char *key = g_utf8_validate(contents, length, NULL) ? outline_find_access_key(contents) : NULL;
    if (!key) {
        g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_FAILED,
                    "%s does not contain an Outline access key (ss://… or ssconf://…)", path);
        return NULL;
    }
    return outline_connection_for_key(key, error);
}

static gboolean export_to_file(NMVpnEditorPlugin *plugin, const char *path, NMConnection *connection, GError **error)
{
    NMSettingVpn *s_vpn = nm_connection_get_setting_vpn(connection);
    const char *key = s_vpn ? nm_setting_vpn_get_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY) : NULL;
    if (!key || !*key) {
        g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_MISSING_PROPERTY,
                    "The connection has no stored access key to export");
        return FALSE;
    }
    /* Only the key: the file can be imported anywhere, including the
     * official Outline client. It is a secret, so only for the user. */
    g_autofree char *data = g_strdup_printf("%s\n", key);
    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_autoptr(GFileOutputStream) out = g_file_replace(file, NULL, FALSE, G_FILE_CREATE_PRIVATE, NULL, error);
    if (!out)
        return FALSE;
    return g_output_stream_write_all(G_OUTPUT_STREAM(out), data, strlen(data), NULL, NULL, error)
        && g_output_stream_close(G_OUTPUT_STREAM(out), NULL, error);
}

static char *get_suggested_filename(NMVpnEditorPlugin *plugin, NMConnection *connection)
{
    const char *id = nm_connection_get_id(connection);
    g_autoptr(GRegex) re = g_regex_new("[^A-Za-z0-9._-]+", 0, 0, NULL);
    g_autofree char *name = g_regex_replace_literal(re, id && *id ? id : "outline", -1, 0, "_", 0, NULL);
    return g_strdup_printf("%s.txt", name);
}

static void get_property(GObject *object, guint prop_id, GValue *value, GParamSpec *pspec)
{
    switch (prop_id) {
    case PROP_NAME:
        g_value_set_string(value, "Outline");
        break;
    case PROP_DESC:
        g_value_set_string(value, "Connect to Outline (Shadowsocks) servers with an Outline access key.");
        break;
    case PROP_SERVICE:
        g_value_set_string(value, NM_DBUS_SERVICE_OUTLINE);
        break;
    default:
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
    }
}

static void outline_editor_plugin_init(OutlineEditorPlugin *plugin)
{
}

static void outline_editor_plugin_class_init(OutlineEditorPluginClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->get_property = get_property;
    g_object_class_override_property(object_class, PROP_NAME, NM_VPN_EDITOR_PLUGIN_NAME);
    g_object_class_override_property(object_class, PROP_DESC, NM_VPN_EDITOR_PLUGIN_DESCRIPTION);
    g_object_class_override_property(object_class, PROP_SERVICE, NM_VPN_EDITOR_PLUGIN_SERVICE);
}

static void outline_editor_plugin_interface_init(NMVpnEditorPluginInterface *iface)
{
    iface->get_editor = get_editor;
    iface->get_capabilities = get_capabilities;
    iface->import_from_file = import_from_file;
    iface->export_to_file = export_to_file;
    iface->get_suggested_filename = get_suggested_filename;
}

OUTLINE_EXPORT NMVpnEditorPlugin *nm_vpn_editor_plugin_factory(GError **error);

NMVpnEditorPlugin *nm_vpn_editor_plugin_factory(GError **error)
{
    g_return_val_if_fail(!error || !*error, NULL);
    return g_object_new(OUTLINE_TYPE_EDITOR_PLUGIN, NULL);
}
