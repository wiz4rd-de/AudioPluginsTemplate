#!/usr/bin/env bash
# Creates a new plugin from one of the example plugins.
#
#   scripts/new-plugin.sh <Name> <PluginCode> <instrument|effect>
#   scripts/new-plugin.sh MyFx Mfx1 effect
#
# <Name>        C++ identifier starting with an upper-case letter. Becomes the directory
#               plugins/<Name>, the CMake target, the class prefix (<Name>AudioProcessor),
#               the binary names and the state type. Rename the host-visible PRODUCT_NAME in
#               plugins/<Name>/CMakeLists.txt if you want spaces in it.
# <PluginCode>  4 letters/digits, exactly one upper-case letter, unique in this repository.
#
# instrument copies ExampleSynth, effect copies ExampleGain. Afterwards build as usual; the
# copied tests run as <Name>Tests.
set -euo pipefail

usage() {
    sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
}

[[ $# -eq 3 ]] || usage
name="$1"
code="$2"
type="$3"

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo"

case "$type" in
    instrument) source_name="ExampleSynth"; source_code="Exsy" ;;
    effect)     source_name="ExampleGain";  source_code="Exgn" ;;
    *) echo "error: type must be 'instrument' or 'effect'" >&2; exit 1 ;;
esac

if [[ ! "$name" =~ ^[A-Z][A-Za-z0-9]{1,40}$ ]]; then
    echo "error: name '$name' must start with an upper-case letter and contain only letters and digits" >&2
    exit 1
fi
if [[ "$name" == Example* ]]; then
    echo "error: names starting with 'Example' clash with the example plugins" >&2
    exit 1
fi
uppercase="${code//[^A-Z]/}"
if [[ ! "$code" =~ ^[A-Za-z0-9]{4}$ || ${#uppercase} -ne 1 ]]; then
    echo "error: plugin code '$code' must be 4 letters/digits with exactly one upper-case letter (e.g. Mfx1)" >&2
    exit 1
fi
if [[ -e "plugins/$name" ]]; then
    echo "error: plugins/$name already exists" >&2
    exit 1
fi
if grep -Eq "PLUGIN_CODE[[:space:]]+$code([[:space:]]|\$)" plugins/*/CMakeLists.txt; then
    echo "error: plugin code '$code' is already used:" >&2
    grep -El "PLUGIN_CODE[[:space:]]+$code([[:space:]]|\$)" plugins/*/CMakeLists.txt >&2
    exit 1
fi
if [[ ! -d "plugins/$source_name" ]]; then
    echo "error: plugins/$source_name (the $type example) is missing" >&2
    exit 1
fi

echo "==> Creating plugins/$name from $source_name"
cp -R "plugins/$source_name" "plugins/$name"

# Rename files and directories whose name contains the example name (deepest first).
find "plugins/$name" -depth -name "*$source_name*" | while read -r path; do
    dir="$(dirname "$path")"
    base="$(basename "$path")"
    mv "$path" "$dir/${base//$source_name/$name}"
done

# Replace identifiers in all files: classes, targets, state type, test names.
find "plugins/$name" -type f -print0 | xargs -0 perl -pi -e "s/\\Q$source_name\\E/$name/g"

# Plugin code, host-visible name and version in the plugin's CMakeLists.txt.
perl -pi -e "s/^(\\s*PLUGIN_CODE\\s+)\\Q$source_code\\E\\b/\${1}$code/;
             s/^(\\s*PRODUCT_NAME\\s+)\"[^\"]*\"/\${1}\"$name\"/;
             s/^(\\s*VERSION\\s+)[0-9.]+/\${1}0.1.0/" "plugins/$name/CMakeLists.txt"

if ! grep -q "PLUGIN_CODE  *$code" "plugins/$name/CMakeLists.txt"; then
    echo "error: could not set the plugin code in plugins/$name/CMakeLists.txt" >&2
    exit 1
fi

echo "add_subdirectory($name)" >> plugins/CMakeLists.txt

cat <<MSG
==> Done: plugins/$name ($type, plugin code $code)

Next steps:
  1. Build and test:   scripts/docker-build.sh     (or: cmake --workflow --preset linux-release)
  2. Set the display name (PRODUCT_NAME) in plugins/$name/CMakeLists.txt.
  3. Replace the example DSP in plugins/$name/source/ and adapt plugins/$name/tests/.
  4. The copy keeps the example's state history (stateVersion, migrations, legacy-state test).
     Before the first release of $name, start its history fresh: see docs/ADDING_A_PLUGIN.md.
  5. Read docs/FIXED_DECISIONS.md before releasing.
MSG
