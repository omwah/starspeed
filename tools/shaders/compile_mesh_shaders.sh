#!/bin/bash
# Compiles the mesh painter's shaders (engine/platform/shaders/mesh.{vert,frag}) to SPIR-V with the
# pinned glslang release, checks the result with spirv-val, and writes engine/platform/shaders/mesh_shaders.h,
# which is committed: no build needs a shader compiler. Needs glslang and spirv-tools (on Ubuntu the packages
# glslang-tools and spirv-tools). Usage: tools/shaders/compile_mesh_shaders.sh [path to glslang]
set -euo pipefail
cd "$(dirname "$0")/../.."
pinned="16.2.0"
glslang="${1:-glslang}"
if ! version=$("$glslang" --version 2>/dev/null | sed -n 's/^Glslang Version: *[0-9]*:\([0-9.]*\).*/\1/p'); then
    echo "compile_mesh_shaders: no glslang at '$glslang'" >&2
    exit 1
fi
if [ "$version" != "$pinned" ]; then
    echo "compile_mesh_shaders: glslang $pinned is wanted, '$glslang' is '$version'" >&2
    exit 1
fi
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"$glslang" -V --target-env vulkan1.0 -o "$out/vert.spv" engine/platform/shaders/mesh.vert
"$glslang" -V --target-env vulkan1.0 -o "$out/frag.spv" engine/platform/shaders/mesh.frag
spirv-val --target-env vulkan1.0 "$out/vert.spv"
spirv-val --target-env vulkan1.0 "$out/frag.spv"
python3 -I - "$out/vert.spv" "$out/frag.spv" engine/platform/shaders/mesh_shaders.h <<'EOF'
import struct, sys
def array(name, path):
    data = open(path, "rb").read()
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    lines = ["inline constexpr std::uint32_t %s[] = {" % name]
    for i in range(0, len(words), 6):
        lines.append("    " + ", ".join("0x%08x" % w for w in words[i:i + 6]) + ",")
    return "\n".join(lines + ["};"])
text = "\n".join([
    "#pragma once",
    "// The mesh painter's shaders as SPIR-V (from mesh.vert and mesh.frag). Written by",
    "// tools/shaders/compile_mesh_shaders.sh: do not edit.",
    "", "#include <cstdint>", "", "namespace starspeed::platform::shaders {", "// clang-format off", "",
    array("mesh_vertex", sys.argv[1]), "", array("mesh_fragment", sys.argv[2]), "",
    "// clang-format on", "} // namespace starspeed::platform::shaders", ""])
open(sys.argv[3], "w").write(text)
EOF
echo "wrote engine/platform/shaders/mesh_shaders.h with glslang $version"
