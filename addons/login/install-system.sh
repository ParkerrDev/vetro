#!/bin/bash
# Run as your normal user. Only the verified login payload crosses into
# the system install. SYSROOT exercises the same staging without elevation.
set -euo pipefail
case ${1:-} in
  ""|--remove) ;;
  *) echo "usage: install-system.sh [--remove]" >&2; exit 2 ;;
esac
if (( EUID == 0 )); then
  echo "Run install-system.sh as your normal user, without sudo." >&2
  exit 1
fi

# Review changes to the greeter and migration together before updating this
# digest. The archive fixes paths, ordering, permissions, ownership and time.
digest=491203c795812f47e7da5f838c0551751da1b8b61a13d538b4e49fbc1709d9f7
cd "$(dirname "$(readlink -f "$0")")/../.."
payload=$(mktemp)
trap 'rm -f "$payload"' EXIT
export LC_ALL=C
unset TAR_OPTIONS
tar --format=ustar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner \
  --mode=u=rwX,go=rX -cf "$payload" addons/login/sddm/vetro migrate-system.sh
if [[ $(sha256sum < "$payload") != "$digest  -" ]]; then
  echo "Login files differ from the reviewed payload. Refusing installation." >&2
  exit 1
fi

install_theme() {
  mkdir -p "$THEMES" "$CONF_DIR"
  rm -rf "$THEMES/vetro"
  cp -R addons/login/sddm/vetro "$THEMES/vetro"
  install -d -o "$owner" -g "$(id -gn "$owner")" -m 755 "$SHARED"
  cat >"$CONF_DIR/99-zz-vetro.conf" <<'CONF'
# Vetro: its login screen (/usr/share/sddm/themes/vetro), read after Omarchy's
# 99-omarchy-login.conf. The theme reads /var/lib/vetro with XMLHttpRequest,
# which Qt only allows with QML_XHR_ALLOW_FILE_READ.
[Theme]
Current=vetro

[General]
GreeterEnvironment=QML_XHR_ALLOW_FILE_READ=1
CONF
  echo "  /usr/share/sddm/themes/vetro, /etc/sddm.conf.d/99-zz-vetro.conf"
  # The earlier login screen's data is carried over before its files go.
  /usr/bin/bash ./migrate-system.sh
}

remove_theme() {
  rm -rf "$THEMES/vetro"
  rm -f "$CONF_DIR/99-zz-vetro.conf"
  echo "  Omarchy's login screen is back (the data in /var/lib/vetro stays)"
}

# Read the already open archive on stdin. Authenticate the private copy
# again before extracting anything, even if the original changed during sudo.
apply_payload() {
  set -euo pipefail
  unset TAR_OPTIONS
  local digest=$1 SYSROOT=$2 owner=$3 action=$4
  local THEMES=$SYSROOT/usr/share/sddm/themes CONF_DIR=$SYSROOT/etc/sddm.conf.d
  local SHARED=$SYSROOT/var/lib/vetro
  export SYSROOT
  stage=$(mktemp -d /tmp/vetro-login.XXXXXXXX)
  trap 'rm -rf "$stage"' EXIT
  cd "$stage"
  cat >payload.tar
  echo "$digest  payload.tar" | sha256sum --check --strict --quiet
  tar -xf payload.tar
  if [[ $action == --remove ]]; then remove_theme; else install_theme; fi
}

if [[ -n ${SYSROOT:-} ]]; then
  (apply_payload "$digest" "$(readlink -f "$SYSROOT")" "$(id -un)" "${1:-}" < "$payload")
else
  # No privileged shell reads a script from the user's checkout.
  program=$(declare -f install_theme remove_theme apply_payload)
  # shellcheck disable=SC2024 # open the payload as the invoking user
  sudo /usr/bin/bash -c "$program"$'\napply_payload "$@"' vetro-login \
    "$digest" "" "$(id -un)" "${1:-}" < "$payload"
fi
