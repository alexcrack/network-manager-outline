/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <NetworkManager.h>

/* Whether text (trimmed) looks like an access key: ss://, ssconf:// or https://. */
gboolean outline_is_access_key(const char *text);

/* The first ss:// or ssconf:// key in text, or NULL. Free with g_free(). */
char *outline_find_access_key(const char *text);

/* A connection name for a key, like the official client: the key's #name,
 * else "Outline (host)", else "Outline". Free with g_free(). */
char *outline_name_for_key(const char *key);

/* Whether text is empty or a list of IP addresses separated by commas or
 * spaces. */
gboolean outline_is_dns_list(const char *text);

/* vpn.persistent. nm_setting_vpn_get_persistent() isn't exported by older
 * libnm (Ubuntu 22.04's 1.36), the property is. */
gboolean outline_vpn_persistent(NMSettingVpn *s_vpn);

/* A new connection for key, as imported from a file: stays connected when
 * the network changes, key stored for the user. */
NMConnection *outline_connection_for_key(const char *key, GError **error);
