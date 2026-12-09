# GNOME support

`gnome/` adds Outline to GNOME Settings, nm-connection-editor and the GNOME
Shell system menu, the same way the other NetworkManager VPN plugins do
(`network-manager-openvpn-gnome` and the like): through libnm's VPN editor
plugin interface and libnma. Unlike the Plasma plugin, these interfaces are
stable: one build works with every GNOME version of its Ubuntu release, and
nothing needs rebuilding after GNOME updates.

## Pieces

| File | Package | Used by |
|---|---|---|
| `libnm-vpn-plugin-outline.so` | `network-manager-outline` | libnm: GNOME Settings, nm-connection-editor, `nmcli connection import/export` |
| `libnm-vpn-plugin-outline-editor.so` (GTK3) | `network-manager-outline-gnome` | nm-connection-editor; GNOME Settings 41 and older (Ubuntu 22.04) |
| `libnm-gtk4-vpn-plugin-outline-editor.so` (GTK4) | `network-manager-outline-gnome` | GNOME Settings 42 and later (Ubuntu 24.04, 26.04) |
| `nm-outline-auth-dialog` | `network-manager-outline-gnome` | nm-applet, GNOME Shell, `nmcli --ask` |

The plugins are in `/usr/lib/<multiarch>/NetworkManager/`, the dialog in
`/usr/libexec/`. `nm-outline-service.name` names them in its `[libnm]` and
`[GNOME]` sections; Plasma ignores both.

**libnm plugin** (`src/nm-outline-editor-plugin.c`). No GTK, so nmcli can use
it. It imports a text file containing an access key (the first `ss://` or
`ssconf://` in it, named like the official client names it, stays connected
when the network changes, key stored for the user), exports the stored key
to a `.txt` file (mode 0600), and loads the editor. GTK3 and GTK4 can't be
mixed in one process, so it picks the editor for the GTK already loaded
(the GTK3-only symbol `gtk_container_add` tells them apart), from its own
directory.

**Editor** (`src/nm-outline-editor.c`). One source built twice, against GTK3 +
libnma and GTK4 + libnma-gtk4. The same settings as in Plasma:

| Field | Setting |
|---|---|
| Access key, with libnma's storage menu (this user / all users / ask every time) | secret `access-key`, `access-key-flags` |
| Stay connected when the network changes | `vpn.persistent` (on for new connections) |
| DNS servers | `dns` |
| IPv6 | `ipv6` |
| Do not route all traffic through the VPN | `never-default` |
| Transport prefix | `transport-prefix` |

It refuses to save a key that doesn't start with `ss://`, `ssconf://` or
`https://` (unless it is asked for on connect) and DNS servers that aren't IP
addresses.

**Auth dialog** (`auth-dialog/main.c`). Asks for the key when it isn't stored
("ask every time") or was rejected. NetworkManager's secret agents run it and
talk to it over stdin/stdout. In *external UI mode* (GNOME Shell, nmcli) it
only describes the question and the agent asks it with its own dialog or
prompt; otherwise (nm-applet) it shows a GTK3 dialog. Hints (`-t`) are
accepted; there is only one secret to ask for.

## Building

```sh
sudo apt install cmake pkgconf libnm-dev libnma-dev libgtk-3-dev libnma-gtk4-dev libgtk-4-dev
make gnome          # gnome/build
make gnome-test     # the editor tests need a display; skipped without one
sudo make install-gnome
```

CMake builds the GTK3 and GTK4 parts if their libnma `-dev` packages are
installed (`-DWITH_GTK3=OFF`/`-DWITH_GTK4=OFF` to leave them out), and the libnm
plugin always. The `.name` file installed by `make install` names the plugin
by its full path (`NMPLUGINDIR`, by default
`/usr/lib/<multiarch>/NetworkManager`).

## Tests

- `test-plugin`: loads the plugin as libnm does
  (`nm_vpn_editor_plugin_load_from_file`) and checks import (keys in text,
  dynamic keys, files that aren't keys), export and the round trip, file
  names and the shared utilities. No display needed.
- `test-editor-gtk3`, `test-editor-gtk4`: get the editor through the plugin,
  so they also check it picks the right GTK, then fill in the fields and
  check what `update_connection` saves: defaults for a new connection,
  existing settings kept, cleared fields removed, invalid input refused,
  "ask every time" saved without a key. They need a display (`xvfb-run` in
  CI and the package build).
- `test-auth-dialog.sh`: the dialog's protocol without a display: stored
  keys passed on, keys not required, external UI mode with and without a
  stored key and after a rejected one.

## Manual testing

On a GNOME desktop (or under KDE, with `nm-connection-editor` from
`network-manager-gnome`):

1. GNOME Settings → Network → VPN → **+**: "Outline" is listed; "Import from
   file…" accepts a `.txt` file with a key.
2. Edit the connection: the fields above load and save (`nmcli -s connection
   show <name>` shows `vpn.data` and the key).
3. Connect from the system menu.
4. With "Ask for this password every time" in the key's storage menu,
   connecting asks for the key: GNOME Shell's dialog, nm-applet's
   `nm-outline-auth-dialog`, or `nmcli --ask connection up <name>`.
