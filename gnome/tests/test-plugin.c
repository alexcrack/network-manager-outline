/* SPDX-License-Identifier: Apache-2.0
 *
 * The libnm plugin, loaded the way libnm loads it, and the shared utilities.
 * No GTK. Usage: test-plugin path/to/libnm-vpn-plugin-outline.so */
#include <glib/gstdio.h>
#include <NetworkManager.h>

#include "nm-outline-service.h"
#include "outline-utils.h"

static const char *plugin_path;
static char *tmpdir;

#define KEY "ss://Y2hhY2hhMjAtaWV0Zi1wb2x5MTMwNTpzZWNyZXQ@1.2.3.4:443/?outline=1#My%20Server"

static NMVpnEditorPlugin *load_plugin(void)
{
    g_autoptr(GError) error = NULL;
    /* check_owner -1: the build tree isn't root's, unlike an installed plugin. */
    NMVpnEditorPlugin *plugin = nm_vpn_editor_plugin_load_from_file(plugin_path, NM_DBUS_SERVICE_OUTLINE, -1,
                                                                    NULL, NULL, &error);
    g_assert_no_error(error);
    g_assert_nonnull(plugin);
    return plugin;
}

static char *write_file(const char *name, const char *contents)
{
    char *path = g_build_filename(tmpdir, name, NULL);
    g_assert_true(g_file_set_contents(path, contents, -1, NULL));
    return path;
}

static void test_properties(void)
{
    g_autoptr(NMVpnEditorPlugin) plugin = load_plugin();
    g_autofree char *name = NULL, *service = NULL;
    g_object_get(plugin, NM_VPN_EDITOR_PLUGIN_NAME, &name, NM_VPN_EDITOR_PLUGIN_SERVICE, &service, NULL);
    g_assert_cmpstr(name, ==, "Outline");
    g_assert_cmpstr(service, ==, NM_DBUS_SERVICE_OUTLINE);
    g_assert_cmpint(nm_vpn_editor_plugin_get_capabilities(plugin), ==,
                    NM_VPN_EDITOR_PLUGIN_CAPABILITY_IMPORT | NM_VPN_EDITOR_PLUGIN_CAPABILITY_EXPORT);
}

static void test_import(void)
{
    g_autoptr(NMVpnEditorPlugin) plugin = load_plugin();
    g_autoptr(GError) error = NULL;
    g_autofree char *path = write_file("key.txt", "Your key:\n\n  " KEY "  \nThanks\n");

    g_autoptr(NMConnection) connection = nm_vpn_editor_plugin_import(plugin, path, &error);
    g_assert_no_error(error);
    g_assert_true(nm_connection_verify(connection, NULL));
    g_assert_cmpstr(nm_connection_get_id(connection), ==, "My Server");
    g_assert_cmpstr(nm_connection_get_connection_type(connection), ==, NM_SETTING_VPN_SETTING_NAME);

    NMSettingVpn *s_vpn = nm_connection_get_setting_vpn(connection);
    g_assert_cmpstr(nm_setting_vpn_get_service_type(s_vpn), ==, NM_DBUS_SERVICE_OUTLINE);
    g_assert_true(outline_vpn_persistent(s_vpn));
    g_assert_cmpstr(nm_setting_vpn_get_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY), ==, KEY);
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY_FLAGS), ==, "1");
}

static void test_import_dynamic(void)
{
    g_autoptr(NMVpnEditorPlugin) plugin = load_plugin();
    g_autoptr(GError) error = NULL;
    g_autofree char *path = write_file("dynamic.txt", "ssconf://keys.example.com/abc/def");
    g_autoptr(NMConnection) connection = nm_vpn_editor_plugin_import(plugin, path, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(nm_connection_get_id(connection), ==, "Outline (keys.example.com)");
}

static void test_import_not_a_key(void)
{
    g_autoptr(NMVpnEditorPlugin) plugin = load_plugin();
    g_autoptr(GError) error = NULL;
    g_autofree char *path = write_file("client.ovpn", "client\nremote vpn.example.com 1194\n");
    g_autoptr(NMConnection) connection = nm_vpn_editor_plugin_import(plugin, path, &error);
    g_assert_null(connection);
    g_assert_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_FAILED);
}

static void test_export(void)
{
    g_autoptr(NMVpnEditorPlugin) plugin = load_plugin();
    g_autoptr(GError) error = NULL;
    g_autoptr(NMConnection) connection = outline_connection_for_key(KEY, &error);
    g_assert_no_error(error);

    g_autofree char *name = nm_vpn_editor_plugin_get_suggested_filename(plugin, connection);
    g_assert_cmpstr(name, ==, "My_Server.txt");

    g_autofree char *path = g_build_filename(tmpdir, name, NULL);
    g_assert_true(nm_vpn_editor_plugin_export(plugin, path, connection, &error));
    g_assert_no_error(error);
    g_autofree char *contents = NULL;
    g_assert_true(g_file_get_contents(path, &contents, NULL, NULL));
    g_assert_cmpstr(contents, ==, KEY "\n");
    GStatBuf st;
    g_assert_cmpint(g_stat(path, &st), ==, 0);
    g_assert_cmpint(st.st_mode & 0077, ==, 0);

    /* ...and back. */
    g_autoptr(NMConnection) imported = nm_vpn_editor_plugin_import(plugin, path, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(nm_setting_vpn_get_secret(nm_connection_get_setting_vpn(imported), NM_OUTLINE_SECRET_ACCESS_KEY),
                    ==, KEY);

    /* Without a stored key there is nothing to export. */
    nm_setting_vpn_remove_secret(nm_connection_get_setting_vpn(connection), NM_OUTLINE_SECRET_ACCESS_KEY);
    g_assert_false(nm_vpn_editor_plugin_export(plugin, path, connection, &error));
    g_assert_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_MISSING_PROPERTY);
}

static void test_name_for_key(void)
{
    static const struct {
        const char *key, *name;
    } cases[] = {
        {KEY, "My Server"},
        {"ss://YWVzLTI1Ni1nY206cGFzcw@[2001:db8::1]:8388#", "Outline (2001:db8::1)"},
        {"ss://YWVzLTI1Ni1nY206cGFzcw@example.com:8388/?outline=1", "Outline (example.com)"},
        {"ss://YWVzLTI1Ni1nY206cGFzc0BleGFtcGxlLmNvbTo4Mzg4", "Outline"},
        {"ss://YWVzLTI1Ni1nY206cGFzc0BleGFtcGxlLmNvbTo4Mzg4#Legacy", "Legacy"},
        {"ssconf://example.com/key#prefix=%16%03&Office", "Office"},
        {"https://example.com/key.json", "Outline (example.com)"},
        {"ss://YWVzLTI1Ni1nY206cGFzcw@1.2.3.4:443#%20", "Outline (1.2.3.4)"},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree char *name = outline_name_for_key(cases[i].key);
        g_assert_cmpstr(name, ==, cases[i].name);
    }
}

static void test_utils(void)
{
    g_assert_true(outline_is_access_key(" ss://abc "));
    g_assert_true(outline_is_access_key("SSCONF://example.com/x"));
    g_assert_true(outline_is_access_key("https://example.com/x"));
    g_assert_false(outline_is_access_key("http://example.com/x"));
    g_assert_false(outline_is_access_key(""));
    g_assert_false(outline_is_access_key(NULL));

    g_assert_true(outline_is_dns_list(""));
    g_assert_true(outline_is_dns_list("1.1.1.1"));
    g_assert_true(outline_is_dns_list("9.9.9.9, 149.112.112.112 2620:fe::fe"));
    g_assert_false(outline_is_dns_list("dns.example.com"));
    g_assert_false(outline_is_dns_list("1.1.1.1,256.0.0.1"));
}

int main(int argc, char *argv[])
{
    g_test_init(&argc, &argv, NULL);
    if (argc != 2)
        g_error("usage: %s path/to/libnm-vpn-plugin-outline.so", argv[0]);
    plugin_path = argv[1];
    tmpdir = g_dir_make_tmp("nm-outline-test-XXXXXX", NULL);

    g_test_add_func("/plugin/properties", test_properties);
    g_test_add_func("/plugin/import", test_import);
    g_test_add_func("/plugin/import-dynamic", test_import_dynamic);
    g_test_add_func("/plugin/import-not-a-key", test_import_not_a_key);
    g_test_add_func("/plugin/export", test_export);
    g_test_add_func("/utils/name-for-key", test_name_for_key);
    g_test_add_func("/utils/misc", test_utils);
    int ret = g_test_run();

    g_autoptr(GDir) dir = g_dir_open(tmpdir, 0, NULL);
    for (const char *f; dir && (f = g_dir_read_name(dir));) {
        g_autofree char *p = g_build_filename(tmpdir, f, NULL);
        g_unlink(p);
    }
    g_rmdir(tmpdir);
    return ret;
}
