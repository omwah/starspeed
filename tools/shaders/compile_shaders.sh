#!/bin/bash
# Compiles every shader of the GPU path (engine/platform/shaders/*.vert and *.frag) to SPIR-V with a pinned
# glslang release (any of those in `pinned`, which write the same header), checks each with spirv-val, and writes
# engine/platform/shaders/shaders.h, which is committed: no
# build needs a shader compiler. A shader NAME.vert is the array NAME_vertex there, NAME.frag NAME_fragment; one that
# asks whether PATTERNED is defined is there a second time with it defined, NAME_patterned_vertex, and one that asks
# for SHARP or CUTOUT again with that, NAME_sharp_fragment, NAME_patterned_sharp_fragment and NAME_cutout_fragment. Needs glslang and spirv-tools (on Ubuntu the packages glslang-tools and spirv-tools).
# Usage: tools/shaders/compile_shaders.sh [path to glslang]
#        tools/shaders/compile_shaders.sh --check [path to glslang]
# With --check nothing is written: the header is made in a temporary place and compared with the committed one, word
# for word; exit status 1 where they differ (a shader changed and the header not written again). Where no pinned glslang or
# no spirv-val is installed, --check says so and ends with exit status 77: the header is then not checked.
set -euo pipefail
cd "$(dirname "$0")/../.."
check=0
if [ "${1:-}" = "--check" ]; then
    check=1
    shift
fi
pinned="16.2.0 16.4.0"
glslang="${1:-glslang}"
header=engine/platform/shaders/shaders.h
version=$("$glslang" --version 2>/dev/null | sed -n 's/^Glslang Version: *[0-9]*:\([0-9.]*\).*/\1/p' || true)
if [ -z "$version" ] || ! command -v spirv-val > /dev/null; then
    if [ $check = 1 ]; then
        echo "shaders: not checked (glslang (one of $pinned) and spirv-val are needed: glslang-tools and spirv-tools on Ubuntu)"
        exit 77
    fi
    echo "compile_shaders: no glslang at '$glslang', or no spirv-val" >&2
    exit 1
fi
if [[ " $pinned " != *" $version "* ]]; then
    if [ $check = 1 ]; then
        echo "shaders: not checked (glslang, one of $pinned, is wanted, '$glslang' is '$version')"
        exit 77
    fi
    echo "compile_shaders: glslang, one of $pinned, is wanted, '$glslang' is '$version'" >&2
    exit 1
fi
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
compiled=()
for source in engine/platform/shaders/*.vert engine/platform/shaders/*.frag; do
    file=$(basename "$source")
    name=${file%.*}
    case $file in
        *.vert) name=${name}_vertex ;;
        *.frag) name=${name}_fragment ;;
    esac
    variants=("$name")
    cut=()
    # (One for a mesh with a pattern or a marking too, from the same source.)
    grep -q "^#ifdef PATTERNED" "$source" && variants+=("${name%_*}_patterned_${name##*_}")
    # (And of each one whose picture cuts holes in it.)
    if grep -q "^#ifdef CUTOUT" "$source"; then
        for variant in "${variants[@]}"; do cut+=("${variant%_*}_cutout_${variant##*_}"); done
    fi
    # (And of each one whose shadows have sharp edges.)
    if grep -q "^#ifdef SHARP" "$source"; then
        for variant in "${variants[@]}"; do variants+=("${variant%_*}_sharp_${variant##*_}"); done
    fi
    for variant in "${variants[@]}" "${cut[@]}"; do
        defined=()
        [[ "$variant" != *_patterned_* ]] || defined+=(-DPATTERNED)
        [[ "$variant" != *_sharp_* ]] || defined+=(-DSHARP)
        [[ "$variant" != *_cutout_* ]] || defined+=(-DCUTOUT)
        "$glslang" -V --target-env vulkan1.0 "${defined[@]}" -o "$out/$variant.spv" "$source" \
            > "$out/$variant.log" || { cat "$out/$variant.log" >&2; exit 1; }
        [ $check = 1 ] || cat "$out/$variant.log"
        spirv-val --target-env vulkan1.0 "$out/$variant.spv"
        compiled+=("$variant=$file=$out/$variant.spv")
    done
done
written=$header
[ $check = 1 ] && written=$out/shaders.h
python3 -I - "$written" "${compiled[@]}" <<'EOF'
import struct, sys
def array(name, path):
    data = open(path, "rb").read()
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    lines = ["inline constexpr std::uint32_t %s[] = {" % name]
    for i in range(0, len(words), 6):
        lines.append("    " + ", ".join("0x%08x" % w for w in words[i:i + 6]) + ",")
    return "\n".join(lines + ["};"])
shaders = sorted(arg.split("=", 2) for arg in sys.argv[2:])
parts = [
    "#pragma once",
    "// The GPU path's shaders as SPIR-V (from engine/platform/shaders/*.vert and *.frag). Written by",
    "// tools/shaders/compile_shaders.sh: do not edit.",
    "", "#include <cstdint>", "", "namespace starspeed::platform::shaders {", "// clang-format off", ""]
for name, source, path in shaders:
    parts += ["// " + source, array(name, path), ""]
parts += ["// clang-format on", "} // namespace starspeed::platform::shaders", ""]
open(sys.argv[1], "w").write("\n".join(parts))
EOF
if [ $check = 1 ]; then
    if cmp -s "$written" "$header"; then
        echo "shaders: $header is what the shaders compile to (glslang $version)"
        exit 0
    fi
    echo "shaders: $header is not what the shaders compile to with glslang $version:" \
        "run tools/shaders/compile_shaders.sh and commit the header"
    diff "$header" "$written" | head -20
    exit 1
fi
echo "wrote $header with glslang $version"
