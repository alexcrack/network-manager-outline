<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="data/icons/nm-outline-dark.svg">
    <img src="data/icons/nm-outline-light.svg" width="128" height="128" alt="nm-outline">
  </picture>
</p>

<h1 align="center">network-manager-outline</h1>

<p align="center">
  Connect to <a href="https://getoutline.org">Outline</a> servers from the KDE Plasma or GNOME network settings.<br>
  No Outline client needed.
</p>

<p align="center">
  <a href="https://launchpad.net/~a13xcrack/+archive/ubuntu/network-manager-outline"><img alt="PPA: ppa:a13xcrack/network-manager-outline" src="https://img.shields.io/badge/PPA-a13xcrack%2Fnetwork--manager--outline-E95420?logo=launchpad&logoColor=white"></a>
  <a href="https://github.com/alexcrack/network-manager-outline/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/alexcrack/network-manager-outline?logo=github&label=release"></a>
  <br>
  <img alt="Go 1.25" src="https://img.shields.io/badge/Go-1.25-00ADD8?logo=go&logoColor=white">
  <img alt="NetworkManager 1.54" src="https://img.shields.io/badge/NetworkManager-1.54-1d99f3">
  <img alt="KDE Plasma 6" src="https://img.shields.io/badge/KDE_Plasma-6-1d99f3?logo=kde&logoColor=white">
  <img alt="GNOME" src="https://img.shields.io/badge/GNOME-GTK3_%7C_GTK4-4a86cf?logo=gnome&logoColor=white">
  <img alt="outline-sdk" src="https://img.shields.io/badge/built_on-outline--sdk-5a5a5a">
</p>

<p align="center">
  <a href="https://launchpad.net/~a13xcrack/+archive/ubuntu/network-manager-outline"><img src="https://media.launchpad.net/lp-badge-kit/launchpad-badge-w160px.png" width="160" height="37" alt="Uses Launchpad: ppa:a13xcrack/network-manager-outline"></a>
</p>

---

A NetworkManager VPN plugin built on
[outline-sdk](https://github.com/OutlineFoundation/outline-sdk). Paste or import
an Outline access key, and the connection appears in the network settings and
the panel like any other VPN, in KDE Plasma and in GNOME.

## Features

- **Native Plasma integration.** "Outline VPN" in *System Settings → Wi-Fi &
  Networking*, connect and disconnect from the panel applet.
- **Native GNOME integration.** "Outline" in *Settings → Network → VPN* and
  nm-connection-editor, connect from the system menu.
- **Access keys as you get them.** Paste a key or import a `.txt` file
  containing one. Static `ss://` keys (Outline, SIP002 and legacy formats) and
  dynamic `ssconf://` keys, fetched from your provider on every connect.
- **Secure key storage.** Store the key in KWallet or the GNOME keyring for
  your user, system-wide, or be asked every time.
- **Everything through the tunnel.** IPv4, IPv6, DNS (no leaks to other links)
  and UDP when the server supports it, with automatic DNS-over-TCP fallback when
  it does not.
- **Stays connected when you switch networks**, without leaking traffic
  while the new network comes up.
- **Clear errors.** A wrong key is reported as a login failure; an unreachable
  server as a connection failure.
- **Works with `nmcli`** too, no GUI required.

## Screenshots

<p align="center">
  <img src="assets/network-manager.png" width="800" alt="The Outline VPN connection in System Settings → Wi-Fi &amp; Networking: access key with storage options, DNS servers, IPv6 mode and transport prefix">
  <br>
  <em>The connection settings in System Settings → Wi-Fi &amp; Networking</em>
</p>

<table align="center">
  <tr>
    <td align="center">
      <img src="assets/connections.png" width="380" alt="The Plasma network applet listing the Outline VPN connection with a Connect button"><br>
      <em>Connect from the network applet</em>
    </td>
    <td align="center">
      <img src="assets/connection-active.png" width="380" alt="The Plasma network applet with the Outline VPN connected, showing its details"><br>
      <em>Connected, with its details</em>
    </td>
  </tr>
</table>

## How it works

```mermaid
flowchart LR
    UI["Plasma settings<br>and applet"] -- connection profile --> NM[NetworkManager]
    NM -- "D-Bus" --> SVC["nm-outline-service<br>(Go, outline-sdk)"]
    SVC -- "tunnel device, addresses, DNS" --> NM
    SVC == "Shadowsocks" ==> OUT[("Outline server")]
```

`nm-outline-service` opens a TUN device and carries its traffic through
outline-sdk's userspace network stack to the Outline server. NetworkManager
does the rest: addresses, routes (including a route to the server that
bypasses the tunnel), DNS through systemd-resolved, and clean teardown.

## Requirements

- Linux with NetworkManager 1.54 and systemd-resolved
- For the settings UI: KDE Plasma 6 (tested on Plasma 6.6.6, Ubuntu 26.04), or
  GNOME (GNOME Settings with GTK3 or GTK4) or nm-connection-editor
- To build: Go 1.25+, a C compiler, CMake; Qt 6 and KF6 development packages
  for Plasma, GTK and libnma development packages for GNOME

## Installation

### From the PPA (recommended)

Packages for Ubuntu 22.04, 24.04 and 26.04 are in the Launchpad PPA
[ppa:a13xcrack/network-manager-outline](https://launchpad.net/~a13xcrack/+archive/ubuntu/network-manager-outline):

```sh
sudo add-apt-repository ppa:a13xcrack/network-manager-outline

# GNOME (Ubuntu 22.04, 24.04, 26.04)
sudo apt install network-manager-outline network-manager-outline-gnome

# KDE Plasma 6 (Ubuntu 26.04)
sudo apt install network-manager-outline plasma-nm-outline

# nmcli only (Ubuntu 22.04 and 24.04 have Plasma 5, which isn't supported)
sudo apt install network-manager-outline
```

If Outline doesn't show up in the settings right away, restart
NetworkManager (`sudo systemctl restart NetworkManager`) and reopen the
settings.

`plasma-nm-outline` is built for one plasma-nm version (see the note below),
so apt may hold back a plasma-nm update until a matching release is in the
PPA.

The `.deb` files are also attached to each
[GitHub release](https://github.com/alexcrack/network-manager-outline/releases),
with a `~ubuntu<version>` suffix (shown as `.ubuntu<version>`) for each
Ubuntu release.

### Building Debian packages yourself

```sh
sudo apt install debhelper golang-go   # plus anything `dpkg-checkbuilddeps` lists
make deb
sudo apt install ./dist/network-manager-outline_*.deb ./dist/network-manager-outline-gnome_*.deb  # and/or plasma-nm-outline
```

This builds three packages: `network-manager-outline` (the service),
`network-manager-outline-gnome` (the GNOME plugin) and `plasma-nm-outline`
(the Plasma plugin). See
[docs/packaging.md](docs/packaging.md).

### From source

```sh
# Build dependencies (Ubuntu)
sudo apt install golang gcc make cmake extra-cmake-modules libnm-dev \
    qt6-base-dev libkf6networkmanagerqt-dev libkf6i18n-dev \
    libkf6coreaddons-dev libkf6widgetsaddons-dev

# Service
make
sudo make install
sudo systemctl restart NetworkManager   # first install only

# GNOME plugin (also needed for importing key files with nmcli)
sudo apt install libnma-dev libgtk-3-dev libnma-gtk4-dev libgtk-4-dev
make gnome
sudo make install-gnome

# Plasma plugin
make plasma
sudo make install-plasma
```

Build as your user and install as root: the install targets never build,
because sudo's `PATH` usually has no `go`. `sudo make uninstall` removes
everything; `PREFIX` and `DESTDIR` work as usual.

> [!IMPORTANT]
> The Plasma plugin links plasma-nm's internal editor library, which has no
> stable ABI, so it only works with the plasma-nm version it was built for.
> The `plasma-nm-outline` package is pinned to that version. After a plasma-nm
> upgrade, rebuild the plugin (`make deb`, or `make plasma && sudo make
> install-plasma`). See [docs/plasma-plugin.md](docs/plasma-plugin.md).

## Usage

### In Plasma

1. Open *System Settings → Wi-Fi & Networking*, click **+** and choose
   **Outline VPN**.
2. Paste your access key and save. Or choose **Import VPN connection…** and
   pick a `.txt` file containing the key.
3. Connect from the network applet in the panel.

### In GNOME

1. Open *Settings → Network*, click **+** next to VPN and choose **Outline**.
   Or choose **Import from file…** and pick a `.txt` file containing the key.
2. Paste your access key and click **Add**.
3. Connect from the system menu.

### With nmcli

```sh
read -rs KEY        # paste the key, then Enter; keeps it out of shell history
nmcli connection add type vpn vpn-type outline con-name outline vpn.secrets "access-key=$KEY"
unset KEY
nmcli connection up outline
```

Or import a text file containing the key:

```sh
nmcli connection import type outline file key.txt
```

### Settings

| Setting | Values | Default |
|---|---|---|
| Access key (`access-key` secret) | `ss://…`, or a dynamic `ssconf://…` / `https://…` key | required |
| DNS servers (`dns`) | IPv4/IPv6 addresses, separated by commas or spaces | `1.1.1.1` |
| IPv6 (`ipv6`) | `tunnel` (through the VPN), `off` (bypasses it) | `tunnel` |
| Default route (`never-default`) | `yes` keeps other traffic off the VPN | `no` |
| Transport prefix (`transport-prefix`) | outline-sdk prefix for TCP, e.g. `split:2`, `tlsfrag:1` | none |
| Stay connected when the network changes (`vpn.persistent`, not in `vpn.data`) | `yes`, `no` | `yes` in Plasma, `no` in nmcli |

With nmcli, set them as `vpn.data`. nmcli separates items with commas, so
separate several DNS servers with spaces:

```sh
nmcli connection modify outline vpn.data "dns=9.9.9.9 149.112.112.112, ipv6=off"
```

To stay connected when the network changes, as Plasma does by default:

```sh
nmcli connection modify outline vpn.persistent yes
```

### Troubleshooting

```sh
journalctl -u NetworkManager -b | grep -i outline
```

The service logs each connection step. Access keys are never logged.

## Development

Pull requests are checked by CI (lint and tests); packages, releases and the
Launchpad PPA are made by manual workflows. See [docs/ci.md](docs/ci.md).

```sh
make lint          # golangci-lint, as in the PR check
make test          # Go tests, including D-Bus tests against a private dbus-daemon
make plasma-test   # loads the built Plasma plugin offscreen and tests it
make gnome-test    # tests the GNOME plugin, editors (need a display) and auth dialog
make icons         # regenerates the SVG and PNG icons (needs inkscape for the PNGs)
```

The TUN test needs root and is skipped otherwise:

```sh
go test -c -o bin/tun.test ./internal/tun && sudo bin/tun.test -test.v
```

<details>
<summary>Repository layout</summary>

| Path | Purpose |
|---|---|
| `cmd/nm-outline-service` | Service entry point |
| `internal/nmvpn` | Pure-Go `org.freedesktop.NetworkManager.VPN.Plugin` D-Bus implementation |
| `internal/outline` | Access keys, settings, outline-sdk stack, connection flow |
| `internal/tun` | TUN device |
| `plasma/` | Plasma (plasma-nm) VPN plugin, Qt 6 / KF6 |
| `data/` | NetworkManager `.name` file, D-Bus policy, icons |
| `docs/` | Plan, architecture, protocol reference |
| `debian/` | Debian packaging |
| `gnome/` | GNOME (libnma) VPN plugin: libnm plugin, GTK3/GTK4 editor, auth dialog |

</details>

## Documentation

- [Plan and status](docs/plan.md): roadmap, decisions, test results
- [Architecture](docs/architecture.md): components, connection lifecycle, routing and DNS
- [NetworkManager VPN D-Bus protocol](docs/nm-vpn-dbus-protocol.md): as implemented, verified against NetworkManager 1.54.3
- [Plasma plugin](docs/plasma-plugin.md): how it is built and why it must be rebuilt after upgrades
- [GNOME support](docs/gnome.md): the libnm plugin, the editors and the auth dialog
- [Packaging](docs/packaging.md): Debian packages and plasma-nm version pinning
- [CI and releases](docs/ci.md): workflows, release process, Launchpad PPA setup

## Roadmap

- [x] Service with `nmcli`
- [x] Plasma plugin
- [x] Dynamic `ssconf://` keys
- [x] Stay connected when the network changes
- [x] Debian packages
- [x] CI and Launchpad PPA releases
- [x] GNOME support

## License

- The service, the GNOME plugin and everything else outside `plasma/`:
  [Apache License 2.0](LICENSE), like outline-sdk.
- The Plasma plugin in `plasma/`: [GNU GPL v2 or later](plasma/LICENSE),
  because it links plasma-nm.
