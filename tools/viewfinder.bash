# Source from the two local launchers. No networking, no capture until requested.
if [[ -n ${XDG_RUNTIME_DIR:-} && -d $XDG_RUNTIME_DIR && -z ${VP_VIEW_DIR:-} ]]; then
    if vp_view_path=$(mktemp -d "$XDG_RUNTIME_DIR/vice-view.XXXXXXXX"); then
        export VP_VIEW_DIR="Z:${vp_view_path//\//\\}"
        export PRESSURE_VESSEL_FILESYSTEMS_RW="${PRESSURE_VESSEL_FILESYSTEMS_RW:+$PRESSURE_VESSEL_FILESYSTEMS_RW:}$vp_view_path"
        /usr/bin/python -I "$(dirname "${BASH_SOURCE[0]}")/viewfinder.py" "$vp_view_path" "$$" </dev/null &
        unset vp_view_path
    fi
fi
