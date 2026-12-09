/* SPDX-License-Identifier: Apache-2.0
 *
 * nm-outline-auth-dialog: asks for the access key when it isn't stored
 * ("Ask for this password every time", or a key that was rejected). Named
 * by auth-dialog= in the [GNOME] section of nm-outline-service.name.
 *
 * NetworkManager's secret agents run it (nm-applet, GNOME Shell, nmcli):
 *
 *   nm-outline-auth-dialog -u UUID -n NAME -s SERVICE [-i] [-r] [-t HINT]... [--external-ui-mode]
 *
 * It reads the connection's data and secrets on stdin (DATA_KEY=/DATA_VAL=,
 * SECRET_KEY=/SECRET_VAL= lines, then DONE) and writes the secrets as
 * "name\nvalue\n" pairs, then an empty line, then waits for QUIT on stdin.
 *
 * With --external-ui-mode it asks nothing itself: it describes the dialog as
 * a key file and the agent shows it (GNOME Shell's own dialog, or nmcli's
 * prompt). */
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <NetworkManager.h>
#include <gtk/gtk.h>

#include "nm-outline-service.h"
#include "outline-utils.h"

#define QUIT_TIMEOUT_MS 20000

/* Waits for the agent to say QUIT (or close stdin), so it reads our output
 * before we exit. */
static void wait_for_quit(void)
{
    GString *line = g_string_new(NULL);
    struct pollfd pfd = {.fd = 0, .events = POLLIN};
    char c;
    while (poll(&pfd, 1, QUIT_TIMEOUT_MS) > 0 && read(0, &c, 1) == 1) {
        if (c != '\n') {
            g_string_append_c(line, c);
            continue;
        }
        if (strcmp(line->str, "QUIT") == 0)
            break;
        g_string_truncate(line, 0);
    }
    g_string_free(line, TRUE);
}

static void print_external_ui(const char *name, const char *existing, gboolean should_ask)
{
    g_autoptr(GKeyFile) keyfile = g_key_file_new();
    g_autofree char *title = g_strdup_printf("Authenticate VPN %s", name);
    g_autofree char *message = g_strdup_printf("An access key is required to connect to the Outline VPN “%s”.", name);

    g_key_file_set_integer(keyfile, "VPN Plugin UI", "Version", 2);
    g_key_file_set_string(keyfile, "VPN Plugin UI", "Description", message);
    g_key_file_set_string(keyfile, "VPN Plugin UI", "Title", title);

    g_key_file_set_string(keyfile, NM_OUTLINE_SECRET_ACCESS_KEY, "Value", existing ? existing : "");
    g_key_file_set_string(keyfile, NM_OUTLINE_SECRET_ACCESS_KEY, "Label", "Access key");
    g_key_file_set_boolean(keyfile, NM_OUTLINE_SECRET_ACCESS_KEY, "IsSecret", TRUE);
    g_key_file_set_boolean(keyfile, NM_OUTLINE_SECRET_ACCESS_KEY, "ShouldAsk", should_ask);

    g_autofree char *data = g_key_file_to_data(keyfile, NULL, NULL);
    fputs(data, stdout);
    fflush(stdout);
}

typedef struct {
    GtkWidget *entry;
    GtkWidget *ok;
    GMainLoop *loop;
    char *key; /* the result, NULL if cancelled */
} Ask;

static void on_entry_changed(GtkWidget *entry, Ask *ask)
{
    gtk_widget_set_sensitive(ask->ok, outline_is_access_key(gtk_entry_get_text(GTK_ENTRY(entry))));
}

static void on_show_key(GtkToggleButton *check, Ask *ask)
{
    gtk_entry_set_visibility(GTK_ENTRY(ask->entry), gtk_toggle_button_get_active(check));
}

static void on_response(GtkDialog *dialog, int response, Ask *ask)
{
    if (response == GTK_RESPONSE_OK)
        ask->key = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(ask->entry))));
    g_main_loop_quit(ask->loop);
}

/* The key from the user, or NULL if cancelled. */
static char *ask_for_key(const char *name, const char *existing, gboolean retry)
{
    Ask ask = {.loop = g_main_loop_new(NULL, FALSE)};
    g_autofree char *title = g_strdup_printf("Authenticate VPN %s", name);

    GtkWidget *dialog = gtk_dialog_new_with_buttons(title, NULL, GTK_DIALOG_MODAL,
                                                    "_Cancel", GTK_RESPONSE_CANCEL, NULL);
    ask.ok = gtk_dialog_add_button(GTK_DIALOG(dialog), "Co_nnect", GTK_RESPONSE_OK);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);
    gtk_window_set_icon_name(GTK_WINDOW(dialog), "dialog-password");
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER);
    gtk_window_set_keep_above(GTK_WINDOW(dialog), TRUE);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), box);

    g_autofree char *text = retry
        ? g_strdup_printf("The access key for the Outline VPN “%s” was not accepted. Enter a valid key.", name)
        : g_strdup_printf("An access key is required to connect to the Outline VPN “%s”.", name);
    GtkWidget *message = gtk_label_new(text);
    gtk_label_set_line_wrap(GTK_LABEL(message), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(message), 50);
    gtk_label_set_xalign(GTK_LABEL(message), 0);
    gtk_box_pack_start(GTK_BOX(box), message, FALSE, FALSE, 0);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *label = gtk_label_new_with_mnemonic("_Access key:");
    ask.entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(ask.entry), FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(ask.entry), TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ask.entry), "ss://… or ssconf://…");
    gtk_entry_set_width_chars(GTK_ENTRY(ask.entry), 40);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), ask.entry);
    gtk_box_pack_start(GTK_BOX(row), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), ask.entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);

    GtkWidget *show = gtk_check_button_new_with_mnemonic("Sho_w key");
    gtk_box_pack_start(GTK_BOX(box), show, FALSE, FALSE, 0);

    g_signal_connect(ask.entry, "changed", G_CALLBACK(on_entry_changed), &ask);
    g_signal_connect(show, "toggled", G_CALLBACK(on_show_key), &ask);
    g_signal_connect(dialog, "response", G_CALLBACK(on_response), &ask);
    g_signal_connect_swapped(dialog, "delete-event", G_CALLBACK(g_main_loop_quit), ask.loop);

    gtk_entry_set_text(GTK_ENTRY(ask.entry), existing ? existing : "");
    on_entry_changed(ask.entry, &ask);

    gtk_widget_show_all(dialog);
    gtk_window_present(GTK_WINDOW(dialog));
    g_main_loop_run(ask.loop);

    gtk_widget_destroy(dialog);
    g_main_loop_unref(ask.loop);
    return ask.key;
}

int main(int argc, char *argv[])
{
    g_autofree char *uuid = NULL, *name = NULL, *service = NULL;
    g_auto(GStrv) hints = NULL;
    gboolean retry = FALSE, allow_interaction = FALSE, external_ui_mode = FALSE;
    GOptionEntry entries[] = {
        {"reprompt", 'r', 0, G_OPTION_ARG_NONE, &retry, "Ask again: the stored key was not accepted", NULL},
        {"uuid", 'u', 0, G_OPTION_ARG_STRING, &uuid, "UUID of the VPN connection", NULL},
        {"name", 'n', 0, G_OPTION_ARG_STRING, &name, "Name of the VPN connection", NULL},
        {"service", 's', 0, G_OPTION_ARG_STRING, &service, "VPN service type", NULL},
        {"allow-interaction", 'i', 0, G_OPTION_ARG_NONE, &allow_interaction, "Allow asking the user", NULL},
        {"external-ui-mode", 0, 0, G_OPTION_ARG_NONE, &external_ui_mode, "Describe the dialog, don't show it", NULL},
        {"hint", 't', 0, G_OPTION_ARG_STRING_ARRAY, &hints, "Secrets to ask for", NULL},
        {NULL},
    };

    g_autoptr(GOptionContext) context = g_option_context_new("- Outline VPN authentication dialog");
    g_option_context_add_main_entries(context, entries, NULL);
    g_autoptr(GError) error = NULL;
    if (!g_option_context_parse(context, &argc, &argv, &error)) {
        fprintf(stderr, "Error parsing options: %s\n", error->message);
        return 1;
    }
    if (!uuid || !name || !service) {
        fprintf(stderr, "Usage: %s -u UUID -n NAME -s %s [-i] [-r] [--external-ui-mode]\n", g_get_prgname(),
                NM_DBUS_SERVICE_OUTLINE);
        return 1;
    }
    if (strcmp(service, NM_DBUS_SERVICE_OUTLINE) != 0) {
        fprintf(stderr, "This dialog only works with the '%s' service\n", NM_DBUS_SERVICE_OUTLINE);
        return 1;
    }

    g_autoptr(GHashTable) data = NULL, secrets = NULL;
    if (!nm_vpn_service_plugin_read_vpn_details(0, &data, &secrets)) {
        fprintf(stderr, "Failed to read the data and secrets of '%s' (%s) from stdin\n", name, uuid);
        return 1;
    }

    NMSettingSecretFlags flags = NM_SETTING_SECRET_FLAG_NONE;
    nm_vpn_service_plugin_get_secret_flags(data, NM_OUTLINE_SECRET_ACCESS_KEY, &flags);
    if (flags & NM_SETTING_SECRET_FLAG_NOT_REQUIRED) {
        if (!external_ui_mode) {
            printf("\n\n");
            fflush(stdout);
            wait_for_quit();
        }
        return 0;
    }

    const char *existing = g_hash_table_lookup(secrets, NM_OUTLINE_SECRET_ACCESS_KEY);
    if (existing && !*existing)
        existing = NULL;
    gboolean should_ask = retry || !existing;

    if (external_ui_mode) {
        print_external_ui(name, existing, should_ask);
        return 0;
    }

    g_autofree char *key = existing ? g_strdup(existing) : NULL;
    if (should_ask && allow_interaction) {
        if (!gtk_init_check(&argc, &argv)) {
            fprintf(stderr, "Can't ask for the access key: no display\n");
            return 1;
        }
        g_free(key);
        key = ask_for_key(name, existing, retry);
        if (!key)
            return 1; /* cancelled */
    }

    if (key && *key)
        printf("%s\n%s\n", NM_OUTLINE_SECRET_ACCESS_KEY, key);
    printf("\n\n");
    fflush(stdout);
    wait_for_quit();
    return 0;
}
