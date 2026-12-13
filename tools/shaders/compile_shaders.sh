#!/bin/bash
# Compiles every shader of the GPU path (engine/platform/shaders/*.vert and *.frag) to SPIR-V with the pinned
# glslang release, checks each with spirv-val, and writes engine/platform/shaders/shaders.h, which is committed: no
# build needs a shader compiler. A shader NAME.vert is the array NAME_vertex there, NAME.frag NAME_fragment. Needs
# glslang and spirv-tools (on Ubuntu the packages glslang-tools and spirv-tools).
# Usage: tools/shaders/compile_shaders.sh [path to glslang]
set -euo pipefail
cd "$(dirname "$0")/../.."
pinned="16.2.0"
glslang="${1:-glslang}"
if ! version=$("$glslang" --version 2>/dev/null | sed -n 's/^Glslang Version: *[0-9]*:\([0-9.]*\).*/\1/p'); then
    echo "compile_shaders: no glslang at '$glslang'" >&2
    exit 1
fi
if [ "$version" != "$pinned" ]; then
    echo "compile_shaders: glslang $pinned is wanted, '$glslang' is '$version'" >&2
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
    "$glslang" -V --target-env vulkan1.0 -o "$out/$name.spv" "$source"
    spirv-val --target-env vulkan1.0 "$out/$name.spv"
    compiled+=("$name=$file=$out/$name.spv")
done
python3 -I - engine/platform/shaders/shaders.h "${compiled[@]}" <<'EOF'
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
echo "wrote engine/platform/shaders/shaders.h with glslang $version"
