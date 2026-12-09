/* SPDX-License-Identifier: Apache-2.0
 *
 * The editor, loaded through the libnm plugin as GNOME Settings and
 * nm-connection-editor do: the plugin must pick the editor built for the GTK
 * of this test (GTK3 or GTK4). Needs a display.
 * Usage: test-editor-gtkN path/to/libnm-vpn-plugin-outline.so */
#include <NetworkManager.h>
#include <gtk/gtk.h>

#include "nm-outline-service.h"
#include "outline-utils.h"

#define KEY "ss://Y2hhY2hhMjAtaWV0Zi1wb2x5MTMwNTpzZWNyZXQ@1.2.3.4:443/?outline=1#Test"

#if GTK_CHECK_VERSION(4, 0, 0)
#define entry_set_text(e, t) gtk_editable_set_text(GTK_EDITABLE(e), t)
#define entry_get_text(e) gtk_editable_get_text(GTK_EDITABLE(e))
#define check_set_active(c, a) gtk_check_button_set_active(GTK_CHECK_BUTTON(c), a)
#define check_get_active(c) gtk_check_button_get_active(GTK_CHECK_BUTTON(c))
#else
#define entry_set_text(e, t) gtk_entry_set_text(GTK_ENTRY(e), t)
#define entry_get_text(e) gtk_entry_get_text(GTK_ENTRY(e))
#define check_set_active(c, a) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c), a)
#define check_get_active(c) gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c))
#endif

static const char *plugin_path;

static GtkWidget *child(GtkWidget *page, const char *name)
{
#if GTK_CHECK_VERSION(4, 0, 0)
    for (GtkWidget *w = gtk_widget_get_first_child(page); w; w = gtk_widget_get_next_sibling(w))
        if (g_strcmp0(gtk_widget_get_name(w), name) == 0)
            return w;
#else
    g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(page));
    for (GList *l = children; l; l = l->next)
        if (g_strcmp0(gtk_widget_get_name(l->data), name) == 0)
            return l->data;
#endif
    g_error("no widget %s", name);
}

static NMVpnEditor *editor_for(NMConnection *connection)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(NMVpnEditorPlugin) plugin =
        nm_vpn_editor_plugin_load_from_file(plugin_path, NM_DBUS_SERVICE_OUTLINE, -1, NULL, NULL, &error);
    g_assert_no_error(error);
    NMVpnEditor *editor = nm_vpn_editor_plugin_get_editor(plugin, connection, &error);
    g_assert_no_error(error);
    g_assert_nonnull(editor);
    g_assert_true(GTK_IS_GRID(nm_vpn_editor_get_widget(editor)));
    return editor;
}

static NMConnection *new_connection(void)
{
    NMConnection *connection = nm_simple_connection_new();
    NMSetting *s_vpn = nm_setting_vpn_new();
    g_object_set(s_vpn, NM_SETTING_VPN_SERVICE_TYPE, NM_DBUS_SERVICE_OUTLINE, NULL);
    nm_connection_add_setting(connection, s_vpn);
    return connection;
}

/* The settings the editor saves, in a new connection. */
static NMSettingVpn *saved(NMVpnEditor *editor, NMConnection *out, GError **error)
{
    if (!nm_vpn_editor_update_connection(editor, out, error))
        return NULL;
    return nm_connection_get_setting_vpn(out);
}

static void on_changed(NMVpnEditor *editor, int *count)
{
    (*count)++;
}

static void test_new(void)
{
    g_autoptr(NMConnection) connection = new_connection();
    g_autoptr(NMVpnEditor) editor = editor_for(connection);
    GtkWidget *page = GTK_WIDGET(nm_vpn_editor_get_widget(editor));
    int changes = 0;
    g_signal_connect(editor, "changed", G_CALLBACK(on_changed), &changes);

    /* Defaults: stay connected, IPv6 through the tunnel. */
    g_assert_true(check_get_active(child(page, "persistent")));
    g_assert_false(check_get_active(child(page, "never-default")));

    /* No key yet: can't be saved. */
    g_autoptr(GError) error = NULL;
    g_autoptr(NMConnection) out1 = nm_simple_connection_new();
    g_assert_null(saved(editor, out1, &error));
    g_assert_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_INVALID_PROPERTY);
    g_clear_error(&error);

    entry_set_text(child(page, "access-key"), " " KEY " ");
    g_assert_cmpint(changes, >, 0);

    g_autoptr(NMConnection) out2 = nm_simple_connection_new();
    NMSettingVpn *s_vpn = saved(editor, out2, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(nm_setting_vpn_get_service_type(s_vpn), ==, NM_DBUS_SERVICE_OUTLINE);
    g_assert_true(outline_vpn_persistent(s_vpn));
    g_assert_cmpstr(nm_setting_vpn_get_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY), ==, KEY);
    /* Stored for the user (agent-owned) by default. */
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY_FLAGS), ==, "1");
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_DNS));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_IPV6));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_NEVER_DEFAULT));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_TRANSPORT_PREFIX));

    /* Bad DNS servers: can't be saved. */
    entry_set_text(child(page, "dns"), "dns.example.com");
    g_autoptr(NMConnection) out3 = nm_simple_connection_new();
    g_assert_null(saved(editor, out3, &error));
    g_assert_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_INVALID_PROPERTY);
}

static void test_existing(void)
{
    g_autoptr(NMConnection) connection = new_connection();
    NMSettingVpn *in = nm_connection_get_setting_vpn(connection);
    nm_setting_vpn_add_data_item(in, NM_OUTLINE_KEY_DNS, "9.9.9.9 149.112.112.112");
    nm_setting_vpn_add_data_item(in, NM_OUTLINE_KEY_IPV6, NM_OUTLINE_IPV6_OFF);
    nm_setting_vpn_add_data_item(in, NM_OUTLINE_KEY_NEVER_DEFAULT, "yes");
    nm_setting_vpn_add_data_item(in, NM_OUTLINE_KEY_TRANSPORT_PREFIX, "split:2");
    nm_setting_set_secret_flags(NM_SETTING(in), NM_OUTLINE_SECRET_ACCESS_KEY, NM_SETTING_SECRET_FLAG_NONE, NULL);
    nm_setting_vpn_add_secret(in, NM_OUTLINE_SECRET_ACCESS_KEY, KEY);

    g_autoptr(NMVpnEditor) editor = editor_for(connection);
    GtkWidget *page = GTK_WIDGET(nm_vpn_editor_get_widget(editor));

    /* An existing connection keeps vpn.persistent=no. */
    g_assert_false(check_get_active(child(page, "persistent")));
    g_assert_true(check_get_active(child(page, "never-default")));
    g_assert_cmpstr(entry_get_text(child(page, "access-key")), ==, KEY);

    g_autoptr(GError) error = NULL;
    g_autoptr(NMConnection) out = nm_simple_connection_new();
    NMSettingVpn *s_vpn = saved(editor, out, &error);
    g_assert_no_error(error);
    g_assert_false(outline_vpn_persistent(s_vpn));
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_DNS), ==, "9.9.9.9 149.112.112.112");
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_IPV6), ==, NM_OUTLINE_IPV6_OFF);
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_NEVER_DEFAULT), ==, "yes");
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_TRANSPORT_PREFIX), ==, "split:2");
    g_assert_cmpstr(nm_setting_vpn_get_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY), ==, KEY);
    /* System-owned (stored for all users), as it was. */
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY_FLAGS), ==, "0");

    /* Changing settings. */
    check_set_active(child(page, "persistent"), TRUE);
    check_set_active(child(page, "never-default"), FALSE);
    entry_set_text(child(page, "dns"), "");
    entry_set_text(child(page, "transport-prefix"), "  ");
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(child(page, "ipv6")), NM_OUTLINE_IPV6_TUNNEL);
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_autoptr(NMConnection) out2 = nm_simple_connection_new();
    s_vpn = saved(editor, out2, &error);
    g_assert_no_error(error);
    g_assert_true(outline_vpn_persistent(s_vpn));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_DNS));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_IPV6));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_NEVER_DEFAULT));
    g_assert_null(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_TRANSPORT_PREFIX));
}

static void test_ask_every_time(void)
{
    g_autoptr(NMConnection) connection = new_connection();
    NMSettingVpn *in = nm_connection_get_setting_vpn(connection);
    nm_setting_vpn_add_data_item(in, NM_OUTLINE_KEY_DNS, "1.1.1.1");
    nm_setting_set_secret_flags(NM_SETTING(in), NM_OUTLINE_SECRET_ACCESS_KEY, NM_SETTING_SECRET_FLAG_NOT_SAVED, NULL);

    g_autoptr(NMVpnEditor) editor = editor_for(connection);

    /* No key, asked for on connect: can be saved, without a secret. */
    g_autoptr(GError) error = NULL;
    g_autoptr(NMConnection) out = nm_simple_connection_new();
    NMSettingVpn *s_vpn = saved(editor, out, &error);
    g_assert_no_error(error);
    g_assert_null(nm_setting_vpn_get_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY));
    g_assert_cmpstr(nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY_FLAGS), ==, "2");
}

int main(int argc, char *argv[])
{
    g_test_init(&argc, &argv, NULL);
#if GTK_CHECK_VERSION(4, 0, 0)
    if (!gtk_init_check())
#else
    if (!gtk_init_check(&argc, &argv))
#endif
    {
        g_test_skip("no display");
        return 77;
    }
    if (argc != 2)
        g_error("usage: %s path/to/libnm-vpn-plugin-outline.so", argv[0]);
    plugin_path = argv[1];

    g_test_add_func("/editor/new", test_new);
    g_test_add_func("/editor/existing", test_existing);
    g_test_add_func("/editor/ask-every-time", test_ask_every_time);
    return g_test_run();
}
