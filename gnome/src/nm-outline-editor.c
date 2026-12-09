/* SPDX-License-Identifier: Apache-2.0
 *
 * The Outline VPN editor: the settings page in GNOME Settings and
 * nm-connection-editor. Built twice from this file, for GTK3
 * (libnm-vpn-plugin-outline-editor.so, with libnma) and GTK4
 * (libnm-gtk4-vpn-plugin-outline-editor.so, with libnma-gtk4); the libnm
 * plugin loads the one matching the process. */
#include <NetworkManager.h>
#include <gtk/gtk.h>
#include <libnma/nma-ui-utils.h>

#include "nm-outline-service.h"
#include "outline-utils.h"

#define OUTLINE_EXPORT __attribute__((visibility("default")))

#if GTK_CHECK_VERSION(4, 0, 0)
#define entry_get_text(e) gtk_editable_get_text(GTK_EDITABLE(e))
#define entry_set_text(e, t) gtk_editable_set_text(GTK_EDITABLE(e), t)
#define check_get_active(c) gtk_check_button_get_active(GTK_CHECK_BUTTON(c))
#define check_set_active(c, a) gtk_check_button_set_active(GTK_CHECK_BUTTON(c), a)
#else
#define entry_get_text(e) gtk_entry_get_text(GTK_ENTRY(e))
#define entry_set_text(e, t) gtk_entry_set_text(GTK_ENTRY(e), t)
#define check_get_active(c) gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c))
#define check_set_active(c, a) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c), a)
#endif

#define OUTLINE_TYPE_EDITOR (outline_editor_get_type())
G_DECLARE_FINAL_TYPE(OutlineEditor, outline_editor, OUTLINE, EDITOR, GObject)

struct _OutlineEditor {
    GObject parent;

    GtkWidget *widget; /* the page, owned */
    GtkWidget *access_key;
    GtkWidget *show_key;
    GtkWidget *persistent;
    GtkWidget *dns;
    GtkWidget *ipv6;
    GtkWidget *never_default;
    GtkWidget *transport_prefix;

    gboolean new_connection;
};

static void outline_editor_interface_init(NMVpnEditorInterface *iface);

G_DEFINE_TYPE_WITH_CODE(OutlineEditor, outline_editor, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(NM_TYPE_VPN_EDITOR, outline_editor_interface_init))

static void changed(OutlineEditor *self)
{
    g_signal_emit_by_name(self, "changed");
}

static void on_show_key(GtkWidget *check, OutlineEditor *self)
{
    gtk_entry_set_visibility(GTK_ENTRY(self->access_key), check_get_active(check));
}

static GtkWidget *heading(const char *text)
{
    GtkWidget *label = gtk_label_new(NULL);
    g_autofree char *markup = g_markup_printf_escaped("<b>%s</b>", text);
    gtk_label_set_markup(GTK_LABEL(label), markup);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    return label;
}

/* A label and its widget in a row of the grid. */
static void add_row(GtkGrid *grid, int row, const char *mnemonic, GtkWidget *widget, const char *tooltip)
{
    GtkWidget *label = gtk_label_new_with_mnemonic(mnemonic);
    gtk_label_set_xalign(GTK_LABEL(label), 1);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), widget);
    gtk_widget_set_margin_start(label, 12);
    gtk_widget_set_hexpand(widget, TRUE);
    if (tooltip) {
        gtk_widget_set_tooltip_text(label, tooltip);
        gtk_widget_set_tooltip_text(widget, tooltip);
    }
    gtk_grid_attach(grid, label, 0, row, 1, 1);
    gtk_grid_attach(grid, widget, 1, row, 1, 1);
}

static GtkWidget *check_row(GtkGrid *grid, int row, const char *mnemonic, const char *tooltip)
{
    GtkWidget *check = gtk_check_button_new_with_mnemonic(mnemonic);
    if (tooltip)
        gtk_widget_set_tooltip_text(check, tooltip);
    gtk_grid_attach(grid, check, 1, row, 1, 1);
    return check;
}

static void build(OutlineEditor *self, NMConnection *connection)
{
    NMSettingVpn *s_vpn = connection ? nm_connection_get_setting_vpn(connection) : NULL;
    const char *value;

    /* A connection made here or not yet saved has no data. */
    self->new_connection = !s_vpn || nm_setting_vpn_get_num_data_items(s_vpn) == 0;

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_start(grid, 12);
    gtk_widget_set_margin_end(grid, 12);
    gtk_widget_set_margin_top(grid, 12);
    gtk_widget_set_margin_bottom(grid, 12);
    GtkGrid *g = GTK_GRID(grid);
    int row = 0;

    gtk_grid_attach(g, heading("General"), 0, row++, 2, 1);

    self->access_key = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(self->access_key), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(self->access_key), "ss://… or ssconf://…");
    value = s_vpn ? nm_setting_vpn_get_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY) : NULL;
    if (value)
        entry_set_text(self->access_key, value);
    add_row(g, row++, "_Access key:", self->access_key, "The ss://… or ssconf://… key from your Outline provider");

    /* Where the key is kept: for this user (the keyring), for all users
     * (the profile), or asked for on every connect. Stored for the user
     * by default, like in Plasma
     * (libnma reads the flags from the setting when given one.) */
    nma_utils_setup_password_storage(self->access_key, NM_SETTING_SECRET_FLAG_AGENT_OWNED,
                                     self->new_connection ? NULL : NM_SETTING(s_vpn),
                                     NM_OUTLINE_SECRET_ACCESS_KEY, FALSE, FALSE);

    self->show_key = check_row(g, row++, "Sho_w key", NULL);
    g_signal_connect(self->show_key, "toggled", G_CALLBACK(on_show_key), self);

    self->persistent = check_row(g, row++, "_Stay connected when the network changes",
                                 "Keep the VPN up while switching networks or reconnecting Wi-Fi, instead of "
                                 "disconnecting it. Traffic is held back until the new network is up, so "
                                 "nothing leaks outside the VPN.");
    check_set_active(self->persistent, self->new_connection || (s_vpn && outline_vpn_persistent(s_vpn)));

    GtkWidget *advanced = heading("Advanced");
    gtk_widget_set_margin_top(advanced, 12);
    gtk_grid_attach(g, advanced, 0, row++, 2, 1);

    self->dns = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(self->dns), NM_OUTLINE_DEFAULT_DNS);
    value = s_vpn ? nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_DNS) : NULL;
    if (value)
        entry_set_text(self->dns, value);
    add_row(g, row++, "_DNS servers:", self->dns, "Comma-separated IPv4 or IPv6 addresses, used through the tunnel");

    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    self->ipv6 = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(self->ipv6), NM_OUTLINE_IPV6_TUNNEL, "Route through the VPN");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(self->ipv6), NM_OUTLINE_IPV6_OFF, "Off (IPv6 bypasses the VPN)");
    value = s_vpn ? nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_IPV6) : NULL;
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(self->ipv6),
                                g_strcmp0(value, NM_OUTLINE_IPV6_OFF) == 0 ? NM_OUTLINE_IPV6_OFF : NM_OUTLINE_IPV6_TUNNEL);
    G_GNUC_END_IGNORE_DEPRECATIONS
    add_row(g, row++, "IPv_6:", self->ipv6, NULL);

    self->never_default = check_row(g, row++, "Do _not route all traffic through the VPN", NULL);
    value = s_vpn ? nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_NEVER_DEFAULT) : NULL;
    check_set_active(self->never_default, g_strcmp0(value, "yes") == 0);

    self->transport_prefix = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(self->transport_prefix), "Optional, e.g. split:2 (TCP only)");
    value = s_vpn ? nm_setting_vpn_get_data_item(s_vpn, NM_OUTLINE_KEY_TRANSPORT_PREFIX) : NULL;
    if (value)
        entry_set_text(self->transport_prefix, value);
    add_row(g, row++, "_Transport prefix:", self->transport_prefix,
            "outline-sdk transport prefix applied below Shadowsocks for TCP connections, "
            "for example split:2 or tlsfrag:1");

    /* Names for the tests. */
    gtk_widget_set_name(self->access_key, "access-key");
    gtk_widget_set_name(self->show_key, "show-key");
    gtk_widget_set_name(self->persistent, "persistent");
    gtk_widget_set_name(self->dns, "dns");
    gtk_widget_set_name(self->ipv6, "ipv6");
    gtk_widget_set_name(self->never_default, "never-default");
    gtk_widget_set_name(self->transport_prefix, "transport-prefix");

    g_signal_connect_swapped(self->access_key, "changed", G_CALLBACK(changed), self);
    g_signal_connect_swapped(self->persistent, "toggled", G_CALLBACK(changed), self);
    g_signal_connect_swapped(self->dns, "changed", G_CALLBACK(changed), self);
    g_signal_connect_swapped(self->ipv6, "changed", G_CALLBACK(changed), self);
    g_signal_connect_swapped(self->never_default, "toggled", G_CALLBACK(changed), self);
    g_signal_connect_swapped(self->transport_prefix, "changed", G_CALLBACK(changed), self);

#if !GTK_CHECK_VERSION(4, 0, 0)
    gtk_widget_show_all(grid);
#endif
    self->widget = g_object_ref_sink(grid);
}

static GObject *get_widget(NMVpnEditor *editor)
{
    return G_OBJECT(OUTLINE_EDITOR(editor)->widget);
}

static void set_data(NMSettingVpn *s_vpn, const char *key, const char *value)
{
    g_autofree char *v = g_strstrip(g_strdup(value ? value : ""));
    if (*v)
        nm_setting_vpn_add_data_item(s_vpn, key, v);
    else
        nm_setting_vpn_remove_data_item(s_vpn, key);
}

static gboolean update_connection(NMVpnEditor *editor, NMConnection *connection, GError **error)
{
    OutlineEditor *self = OUTLINE_EDITOR(editor);
    const char *key = entry_get_text(self->access_key);
    const char *dns = entry_get_text(self->dns);
    NMSettingSecretFlags flags = nma_utils_menu_to_secret_flags(self->access_key);
    gboolean ask = flags & (NM_SETTING_SECRET_FLAG_NOT_SAVED | NM_SETTING_SECRET_FLAG_NOT_REQUIRED);

    /* An empty key is fine when it is asked for on connect. */
    if (!(ask && (!key || !*key)) && !outline_is_access_key(key)) {
        g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_INVALID_PROPERTY,
                    "The access key must start with ss://, ssconf:// or https://");
        return FALSE;
    }
    if (!outline_is_dns_list(dns)) {
        g_set_error(error, NM_CONNECTION_ERROR, NM_CONNECTION_ERROR_INVALID_PROPERTY,
                    "DNS servers must be IP addresses separated by commas");
        return FALSE;
    }

    NMSettingVpn *s_vpn = NM_SETTING_VPN(nm_setting_vpn_new());
    g_object_set(s_vpn,
                 NM_SETTING_VPN_SERVICE_TYPE, NM_DBUS_SERVICE_OUTLINE,
                 NM_SETTING_VPN_PERSISTENT, check_get_active(self->persistent),
                 NULL);

    /* nmcli and the service read DNS servers separated by commas or spaces;
     * store them as typed. */
    set_data(s_vpn, NM_OUTLINE_KEY_DNS, dns);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    const char *ipv6 = gtk_combo_box_get_active_id(GTK_COMBO_BOX(self->ipv6));
    G_GNUC_END_IGNORE_DEPRECATIONS
    if (g_strcmp0(ipv6, NM_OUTLINE_IPV6_OFF) == 0)
        nm_setting_vpn_add_data_item(s_vpn, NM_OUTLINE_KEY_IPV6, NM_OUTLINE_IPV6_OFF);
    if (check_get_active(self->never_default))
        nm_setting_vpn_add_data_item(s_vpn, NM_OUTLINE_KEY_NEVER_DEFAULT, "yes");
    set_data(s_vpn, NM_OUTLINE_KEY_TRANSPORT_PREFIX, entry_get_text(self->transport_prefix));

    nm_setting_set_secret_flags(NM_SETTING(s_vpn), NM_OUTLINE_SECRET_ACCESS_KEY, flags, NULL);
    if (!ask && key && *key) {
        g_autofree char *k = g_strstrip(g_strdup(key));
        nm_setting_vpn_add_secret(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY, k);
    }
    /* Keep the storage menu in sync with what is saved. */
    nma_utils_update_password_storage(self->access_key, flags, NM_SETTING(s_vpn), NM_OUTLINE_SECRET_ACCESS_KEY);

    nm_connection_add_setting(connection, NM_SETTING(s_vpn));
    return TRUE;
}

static void outline_editor_init(OutlineEditor *self)
{
}

static void dispose(GObject *object)
{
    OutlineEditor *self = OUTLINE_EDITOR(object);
    if (self->widget) {
        g_signal_handlers_disconnect_by_data(self->access_key, self);
        g_signal_handlers_disconnect_by_data(self->show_key, self);
        g_signal_handlers_disconnect_by_data(self->persistent, self);
        g_signal_handlers_disconnect_by_data(self->dns, self);
        g_signal_handlers_disconnect_by_data(self->ipv6, self);
        g_signal_handlers_disconnect_by_data(self->never_default, self);
        g_signal_handlers_disconnect_by_data(self->transport_prefix, self);
    }
    g_clear_object(&self->widget);
    G_OBJECT_CLASS(outline_editor_parent_class)->dispose(object);
}

static void outline_editor_class_init(OutlineEditorClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = dispose;
}

static void outline_editor_interface_init(NMVpnEditorInterface *iface)
{
    iface->get_widget = get_widget;
    iface->update_connection = update_connection;
}

OUTLINE_EXPORT NMVpnEditor *nm_vpn_editor_factory_outline(NMVpnEditorPlugin *plugin, NMConnection *connection,
                                                          GError **error);

NMVpnEditor *nm_vpn_editor_factory_outline(NMVpnEditorPlugin *plugin, NMConnection *connection, GError **error)
{
    g_return_val_if_fail(!error || !*error, NULL);
    OutlineEditor *self = g_object_new(OUTLINE_TYPE_EDITOR, NULL);
    build(self, connection);
    return NM_VPN_EDITOR(self);
}
