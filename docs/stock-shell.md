# Stock Omarchy shell with Vetro glass

Create `~/.config/vetro/stock-shell` before installing or enabling Vetro to keep
Omarchy's menu, workspace widget, notifications, OSD and lock screen. This profile
installs only the glass bar and its fallback background plugin, plus the shared
visual styling. It does not install the launch/theme addons or notification daemon.
The marker survives updates. The bar builder preserves stock gestures in either
profile and changes only the background pane and its layer namespace.

For an existing installation, disable the Vetro clones through `omarchy plugin
disable`, restore the corresponding stock plugins, and disable the launch cards
and notification centre before unregistering their links. Do not switch lock
plugins while the session is locked. Preserve settings and source work outside
the shell's watched plugin directory. Disable/uninstall the optional launch/theme
addons separately: the marker prevents reinstallation but does not delete user data.

This profile still includes the glass engine, window styling, GTK/Qt transparency,
terminal overlays and optional existing personal settings. It is not a stock
Hyprland installation. Remove the marker to opt back into the full shell on the
next installation; doing so is an explicit choice, never an update migration.

Validation: `bash tests/stock-shell.sh` exercises first install, repeat install,
on/off and preservation of stock components. `bash tests/qml.sh` compiles against
the installed Omarchy shell. The bar builder rejects unsupported upstream layouts
and falls back to the stock bar.
