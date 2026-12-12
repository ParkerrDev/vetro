#!/bin/bash
# A thin install must leave Omarchy's core services and widgets in place,
# including after another install or on/off cycle.
set -uo pipefail
# shellcheck source=lib.sh
# shellcheck source-path=SCRIPTDIR
. "$(dirname "$(readlink -f "$0")")/lib.sh"
make_bin
new_home thin
mkdir -p "$H/.config/vetro"
touch "$H/.config/vetro/stock-shell"
for pass in first repeated; do
  run "$REPO/install.sh" --no-build >"$WORK/install-$pass.out" 2>&1 || fail "install failed"
  run vetro on >"$WORK/on-$pass.out" 2>&1 || fail "on failed"
  is "$pass: stock menu and workspaces" 'omarchy.menu omarchy.workspaces' "$(jq -r '.bar.layout.left | map(.id) | join(" ")' "$H/.config/omarchy/shell.json")"
  is "$pass: no stock service disabled" 0 "$(jq '.disabledPlugins // [] | length' "$H/.config/omarchy/shell.json")"
  is "$pass: glass bar selected" vetro.bar "$(jq -r '.bar.id' "$H/.config/omarchy/shell.json")"
  no "$pass: no launch addon" test -e "$H/.local/state/vetro/addons/launch"
  no "$pass: no custom lock" test -e "$H/.config/omarchy/plugins/vetro.lock"
  lacks "$pass: stock gestures preserved" "$H/.config/omarchy/plugins/vetro.bar/Bar.qml" 'vetroGestures'
done
run vetro off >"$WORK/off.out" 2>&1 || fail "off failed"
is 'off restores stock bar' null "$(jq -r '.bar.id' "$H/.config/omarchy/shell.json")"
finish
