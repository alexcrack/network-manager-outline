/* SPDX-License-Identifier: Apache-2.0 */
#include "outline-utils.h"

#include <string.h>

#include "nm-outline-service.h"

gboolean outline_is_access_key(const char *text)
{
    g_autofree char *t = g_strstrip(g_strdup(text ? text : ""));
    return g_ascii_strncasecmp(t, "ss://", 5) == 0 || g_ascii_strncasecmp(t, "ssconf://", 9) == 0
        || g_ascii_strncasecmp(t, "https://", 8) == 0;
}

char *outline_find_access_key(const char *text)
{
    g_autoptr(GRegex) re = g_regex_new("\\b(ssconf|ss)://\\S+", G_REGEX_CASELESS, 0, NULL);
    g_autoptr(GMatchInfo) match = NULL;
    if (!text || !g_regex_match(re, text, 0, &match))
        return NULL;
    return g_match_info_fetch(match, 0);
}

char *outline_name_for_key(const char *key)
{
    g_autofree char *k = g_strstrip(g_strdup(key ? key : ""));

    /* The first &-separated fragment entry that is not a key=value pair. */
    const char *hash = strchr(k, '#');
    if (hash) {
        g_auto(GStrv) parts = g_strsplit(hash + 1, "&", -1);
        for (char **p = parts; *p; p++) {
            if (**p == '\0' || strchr(*p, '='))
                continue;
            g_autofree char *name = g_uri_unescape_string(*p, NULL);
            if (name && g_utf8_validate(name, -1, NULL)) {
                g_strstrip(name);
                if (*name)
                    return g_steal_pointer(&name);
            }
        }
    }

    /* SIP002 and dynamic keys have a readable host (for dynamic keys, the
     * key server's); legacy all-base64 ss:// keys do not. */
    const char *sep = strstr(k, "://");
    if (sep) {
        g_autofree char *scheme = g_ascii_strdown(k, sep - k);
        const char *auth = sep + 3;
        g_autofree char *authority = g_strndup(auth, strcspn(auth, "/?#"));
        const char *at = strrchr(authority, '@');
        const char *host = at ? at + 1 : authority;
        gboolean dynamic = strcmp(scheme, "ss") != 0;
        g_autofree char *h = NULL;
        if (host[0] == '[') /* like QUrl::host() in Plasma: without brackets */
            h = g_strndup(host + 1, strcspn(host + 1, "]"));
        else
            h = g_strndup(host, strcspn(host, ":"));
        if ((dynamic || at) && *h)
            return g_strdup_printf("Outline (%s)", h);
    }
    return g_strdup("Outline");
}

gboolean outline_is_dns_list(const char *text)
{
    g_auto(GStrv) items = g_strsplit_set(text ? text : "", ", \t", -1);
    for (char **i = items; *i; i++) {
        if (**i == '\0')
            continue;
        g_autoptr(GInetAddress) addr = g_inet_address_new_from_string(*i);
        if (!addr)
            return FALSE;
    }
    return TRUE;
}

gboolean outline_vpn_persistent(NMSettingVpn *s_vpn)
{
    gboolean persistent = FALSE;
    g_object_get(s_vpn, NM_SETTING_VPN_PERSISTENT, &persistent, NULL);
    return persistent;
}

NMConnection *outline_connection_for_key(const char *key, GError **error)
{
    NMConnection *connection = nm_simple_connection_new();
    g_autofree char *name = outline_name_for_key(key);
    g_autofree char *uuid = nm_utils_uuid_generate();

    NMSetting *s_con = nm_setting_connection_new();
    g_object_set(s_con,
                 NM_SETTING_CONNECTION_ID, name,
                 NM_SETTING_CONNECTION_UUID, uuid,
                 NM_SETTING_CONNECTION_TYPE, NM_SETTING_VPN_SETTING_NAME,
                 NULL);
    nm_connection_add_setting(connection, s_con);

    NMSetting *s_vpn = nm_setting_vpn_new();
    g_object_set(s_vpn,
                 NM_SETTING_VPN_SERVICE_TYPE, NM_DBUS_SERVICE_OUTLINE,
                 NM_SETTING_VPN_PERSISTENT, TRUE,
                 NULL);
    nm_setting_set_secret_flags(s_vpn, NM_OUTLINE_SECRET_ACCESS_KEY, NM_SETTING_SECRET_FLAG_AGENT_OWNED, NULL);
    g_autofree char *k = g_strstrip(g_strdup(key));
    nm_setting_vpn_add_secret(NM_SETTING_VPN(s_vpn), NM_OUTLINE_SECRET_ACCESS_KEY, k);
    nm_connection_add_setting(connection, s_vpn);

    if (!nm_connection_normalize(connection, NULL, NULL, error)) {
        g_object_unref(connection);
        return NULL;
    }
    return connection;
}
