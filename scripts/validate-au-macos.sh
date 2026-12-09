#!/usr/bin/env bash
# macOS: installs every built Audio Unit into ~/Library/Audio/Plug-Ins/Components and validates it
# with Apple's auval and with pluginval. Used by CI; works locally too.
#
#   scripts/validate-au-macos.sh <build-dir> [config]     e.g. build/macos-release
set -euo pipefail

build_dir="${1:?usage: $0 <build-dir> [config]}"
config="${2:-Release}"
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
components_dir="$HOME/Library/Audio/Plug-Ins/Components"

version="$(sed -n 's/^set(TEMPLATE_PLUGINVAL_VERSION "\(.*\)")/\1/p' "$repo/cmake/Versions.cmake")"
pluginval="$repo/.cache/deps/pluginval-$version-macOS/pluginval.app/Contents/MacOS/pluginval"
strictness="${PLUGINVAL_STRICTNESS:-10}"

shopt -s nullglob
components=("$build_dir"/plugins/*/*_artefacts/AU/*.component "$build_dir"/plugins/*/*_artefacts/"$config"/AU/*.component)
if [[ ${#components[@]} -eq 0 ]]; then
    echo "error: no .component found below $build_dir/plugins" >&2
    exit 1
fi

mkdir -p "$components_dir"
for component in "${components[@]}"; do
    rm -rf "$components_dir/$(basename "$component")"
    cp -R "$component" "$components_dir/"
done

# Make the system pick up the newly installed components.
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
auval -a >/dev/null

status=0
for component in "${components[@]}"; do
    installed="$components_dir/$(basename "$component")"
    plist="$installed/Contents/Info.plist"
    type="$(/usr/libexec/PlistBuddy -c 'Print :AudioComponents:0:type' "$plist")"
    subtype="$(/usr/libexec/PlistBuddy -c 'Print :AudioComponents:0:subtype' "$plist")"
    manufacturer="$(/usr/libexec/PlistBuddy -c 'Print :AudioComponents:0:manufacturer' "$plist")"

    echo "==> auval -strict -v $type $subtype $manufacturer ($(basename "$component"))"
    if ! auval -strict -v "$type" "$subtype" "$manufacturer"; then
        status=1
    fi

    if [[ -x "$pluginval" ]]; then
        echo "==> pluginval (AU) $(basename "$component")"
        if ! "$pluginval" --strictness-level "$strictness" --validate-in-process --validate "$installed"; then
            status=1
        fi
    else
        echo "warning: pluginval not found at $pluginval (configure with tests enabled first)" >&2
    fi
done

exit $status
