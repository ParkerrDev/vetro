#!/bin/bash
# Run from the repository root. Give two trusted, ABI-matched plugins.
set -euo pipefail
ref=$(realpath -e "${1:?reference plugin required}")
candidate=$(realpath -e "${2:?candidate plugin required}")
batches=${BATCHES:-6}
[[ $batches =~ ^[1-9][0-9]?$ ]] || exit 2
REGRESS_WORK=$(mktemp -d)
export REGRESS_WORK
echo "Measurements in $REGRESS_WORK"
source engine/tests/regress/nest.sh
nest_prepare
name="slop$$"
desk="$XDG_RUNTIME_DIR/agent-ws/desks/$name"
config() {
    sed 's/1600x1000@30/2560x1600@60/; s/scale = 1 })/scale = 1.6, transform = '"$1"' })/' ~/.local/share/agent-workspace/desk.lua > "$W/custom.lua"
    grep -v '^hl.monitor' "$W/lab.lua" >> "$W/custom.lua"
}
config 0
if [ "${XRAY:-0}" = 1 ]; then
    sed -i '/for ns in glass.only/i\    hg.preset("tested", { inherits = glass.preset, xray = true })' "$W/custom.lua"
    sed -i 's/hg.layer(ns, { preset = glass.preset/hg.layer(ns, { preset = "tested"/' "$W/custom.lua"
fi
AGENT_WS_DESK_CONFIG="$W/custom.lua" agent-ws new "$name"
trap 'agent-ws close "$name"' EXIT
SIG=$(cat "$desk/instance")
WL=$(cat "$desk/socket")
[[ -n $SIG && -n $WL && $SIG != "$HYPRLAND_INSTANCE_SIGNATURE" && $WL != "$WAYLAND_DISPLAY" ]] || exit 1
nctl monitors -j | jq -c '.[]|[.name,.width,.height,.scale,.transform]'
NP=$(hyprctl instances -j | jq -r --arg id "$SIG" '.[]|select(.instance==$id)|.pid')
[[ $NP =~ ^[0-9]+$ && $NP != "$(live_pid)" ]] || exit 1
nest_glass dark "${PRESET:-tuned}" "lab:bar lab:launch lab:weather lab:notif lab:menu lab:full" 0.04 true
nest_scene "${SCENE:-desk-live}"
i=0
for ((batch=0;batch<batches;batch++)); do
    for build in "$ref" "$candidate" "$candidate" "$ref"; do
        nctl plugin load "$build"
        sleep 0.5
        nctl reload
        sleep 1.3
        [[ -z $(nctl configerrors | tr -d '[:space:]') ]] || { nctl configerrors; exit 1; }
        nest_mode
        nctl hyprglass panes > "$W/$i.panes"
        if [ "${SCENE:-desk-live}" != desk-live ]; then
            agent-ws shot "$name" "$W/$i.png"
            sleep 0.4
            agent-ws shot "$name" "$W/$i-again.png"
        else
            nctl hyprglass stats reset
            gpu=$(nest_gpu_ns)
            sleep 2
            diff=$(($(nest_gpu_ns)-gpu))
            nctl -j hyprglass stats > "$W/$i.json"
            echo "$diff" >"$W/$i.ns"
            jq -ce 'select(.timersEnabled and .timersAvailable) | .monitors[0] | select(.frames >= 50 and .layerGlassDraws == .frames * 5) | [.frames, (.stageTimersAvgMicroseconds | .model_glass + .model_field + .model_sample)]' "$W/$i.json"
        fi
        nctl plugin unload "$build"
        sleep 0.5
        i=$((i+1))
    done
done
if [[ ${SCENE:-desk-live} != desk-live ]]; then
    for shot in "$W"/*.png; do
        cmp "$W/0.png" "$shot"
    done
    echo "All captures match."
else
    python3 engine/kern/bench/gpu.py "$W"
fi
