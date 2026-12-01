#!/usr/bin/env python3
"""Writes engine/platform/shaders/mesh_shaders.h: the mesh painter's two shaders as SPIR-V words.

The shaders are engine/platform/shaders/mesh.vert and mesh.frag; `compile_mesh_shaders.sh` makes
the header from them with the pinned glslang. This script writes the same two programs, instruction
by instruction, for a machine without glslang: what it writes is checked by the GPU tests, which
draw with it. Run with `python3 -I`.
"""
import os
import struct
import sys

# Opcodes, decorations and enumerants of SPIR-V 1.0 used below.
OP = dict(Capability=17, ExtInstImport=11, ExtInst=12, MemoryModel=14, EntryPoint=15,
          ExecutionMode=16, Decorate=71, MemberDecorate=72, TypeVoid=19, TypeInt=21,
          TypeFloat=22, TypeVector=23, TypeMatrix=24, TypeImage=25, TypeSampledImage=27,
          TypeStruct=30, TypePointer=32, TypeFunction=33, Constant=43, Variable=59, Load=61,
          Store=62, AccessChain=65, Function=54, Label=248, Return=253, FunctionEnd=56,
          VectorShuffle=79, CompositeConstruct=80, CompositeExtract=81, ImageSampleImplicitLod=87,
          FAdd=129, FMul=133, VectorTimesScalar=142, MatrixTimesVector=145, Dot=148)
BLOCK, COL_MAJOR, MATRIX_STRIDE, BUILT_IN, LOCATION, BINDING, DESCRIPTOR_SET, OFFSET = (
    2, 5, 7, 11, 30, 33, 34, 35)
POSITION = 0
UNIFORM_CONSTANT, INPUT, UNIFORM, OUTPUT = 0, 1, 2, 3
VERTEX, FRAGMENT = 0, 4
ORIGIN_UPPER_LEFT = 7
FMIN, FMAX = 37, 40  # GLSL.std.450


class Module:
    """A SPIR-V module built up a section at a time, with ids handed out by name."""

    def __init__(self):
        self.ids = {}
        self.head, self.notes, self.types, self.body = [], [], [], []

    def id(self, name):
        if name not in self.ids:
            self.ids[name] = len(self.ids) + 1
        return self.ids[name]

    @staticmethod
    def words(op, args):
        out = []
        for a in args:
            if isinstance(a, bytes):
                raw = a + b"\0" * (4 - len(a) % 4)
                out += struct.unpack("<%dI" % (len(raw) // 4), raw)
            elif isinstance(a, float):
                out.append(struct.unpack("<I", struct.pack("<f", a))[0])
            else:
                out.append(a)
        return [((len(out) + 1) << 16) | OP[op]] + out

    def ins(self, section, op, *args):
        resolved = [self.id(a) if isinstance(a, str) else a for a in args]
        section.append(self.words(op, resolved))

    def binary(self):
        bound = len(self.ids) + 1
        words = [0x07230203, 0x00010000, 0, bound, 0]
        for section in (self.head, self.notes, self.types, self.body):
            for i in section:
                words += i
        return words


def common_types(m):
    t = m.types
    m.ins(t, "TypeVoid", "void")
    m.ins(t, "TypeFunction", "fn", "void")
    m.ins(t, "TypeFloat", "float", 32)
    m.ins(t, "TypeInt", "int", 32, 1)
    m.ins(t, "TypeVector", "v2", "float", 2)
    m.ins(t, "TypeVector", "v3", "float", 3)
    m.ins(t, "TypeVector", "v4", "float", 4)
    m.ins(t, "Constant", "int", "i0", 0)
    m.ins(t, "Constant", "int", "i1", 1)
    m.ins(t, "Constant", "float", "f0", 0.0)
    m.ins(t, "Constant", "float", "f1", 1.0)


def vertex():
    """mesh.vert: the position by the draw's matrix; its picture place passed on; its light."""
    m = Module()
    m.ins(m.head, "Capability", 1)
    m.ins(m.head, "ExtInstImport", "glsl", b"GLSL.std.450")
    m.ins(m.head, "MemoryModel", 0, 1)
    m.ins(m.head, "EntryPoint", VERTEX, "main", b"main", "position", "normal", "uv",
          "gl_position", "out_uv", "out_shade")
    n = m.notes
    m.ins(n, "Decorate", "position", LOCATION, 0)
    m.ins(n, "Decorate", "normal", LOCATION, 1)
    m.ins(n, "Decorate", "uv", LOCATION, 2)
    m.ins(n, "Decorate", "gl_position", BUILT_IN, POSITION)
    m.ins(n, "Decorate", "out_uv", LOCATION, 0)
    m.ins(n, "Decorate", "out_shade", LOCATION, 1)
    m.ins(n, "Decorate", "draw", BLOCK)
    m.ins(n, "MemberDecorate", "draw", 0, COL_MAJOR)
    m.ins(n, "MemberDecorate", "draw", 0, OFFSET, 0)
    m.ins(n, "MemberDecorate", "draw", 0, MATRIX_STRIDE, 16)
    m.ins(n, "MemberDecorate", "draw", 1, OFFSET, 64)
    m.ins(n, "Decorate", "draw_var", DESCRIPTOR_SET, 1)
    m.ins(n, "Decorate", "draw_var", BINDING, 0)
    common_types(m)
    t = m.types
    m.ins(t, "TypeMatrix", "mat4", "v4", 4)
    m.ins(t, "TypeStruct", "draw", "mat4", "v4")
    m.ins(t, "TypePointer", "p_draw", UNIFORM, "draw")
    m.ins(t, "TypePointer", "p_u_mat4", UNIFORM, "mat4")
    m.ins(t, "TypePointer", "p_u_v4", UNIFORM, "v4")
    m.ins(t, "TypePointer", "p_in_v3", INPUT, "v3")
    m.ins(t, "TypePointer", "p_in_v2", INPUT, "v2")
    m.ins(t, "TypePointer", "p_out_v4", OUTPUT, "v4")
    m.ins(t, "TypePointer", "p_out_v2", OUTPUT, "v2")
    m.ins(t, "TypePointer", "p_out_f", OUTPUT, "float")
    m.ins(t, "Variable", "p_draw", "draw_var", UNIFORM)
    m.ins(t, "Variable", "p_in_v3", "position", INPUT)
    m.ins(t, "Variable", "p_in_v3", "normal", INPUT)
    m.ins(t, "Variable", "p_in_v2", "uv", INPUT)
    m.ins(t, "Variable", "p_out_v4", "gl_position", OUTPUT)
    m.ins(t, "Variable", "p_out_v2", "out_uv", OUTPUT)
    m.ins(t, "Variable", "p_out_f", "out_shade", OUTPUT)
    b = m.body
    m.ins(b, "Function", "void", "main", 0, "fn")
    m.ins(b, "Label", "entry")
    # gl_Position = clip * vec4(position, 1.0);
    m.ins(b, "AccessChain", "p_u_mat4", "clip_ptr", "draw_var", "i0")
    m.ins(b, "Load", "mat4", "clip", "clip_ptr")
    m.ins(b, "Load", "v3", "pos", "position")
    m.ins(b, "CompositeConstruct", "v4", "pos4", "pos", "f1")
    m.ins(b, "MatrixTimesVector", "v4", "placed", "clip", "pos4")
    m.ins(b, "Store", "gl_position", "placed")
    # out_uv = uv;
    m.ins(b, "Load", "v2", "uv_in", "uv")
    m.ins(b, "Store", "out_uv", "uv_in")
    # out_shade = light.w + max(dot(normal, light.xyz), 0.0);
    m.ins(b, "AccessChain", "p_u_v4", "light_ptr", "draw_var", "i1")
    m.ins(b, "Load", "v4", "light", "light_ptr")
    m.ins(b, "VectorShuffle", "v3", "towards", "light", "light", 0, 1, 2)
    m.ins(b, "Load", "v3", "facing", "normal")
    m.ins(b, "Dot", "float", "lit", "facing", "towards")
    m.ins(b, "ExtInst", "float", "lit_or_none", "glsl", FMAX, "lit", "f0")
    m.ins(b, "CompositeExtract", "float", "ambient", "light", 3)
    m.ins(b, "FAdd", "float", "shade", "ambient", "lit_or_none")
    m.ins(b, "Store", "out_shade", "shade")
    m.ins(b, "Return")
    m.ins(b, "FunctionEnd")
    return m.binary()


def fragment():
    """mesh.frag: the picture's colour times the base colour, its light at most full."""
    m = Module()
    m.ins(m.head, "Capability", 1)
    m.ins(m.head, "ExtInstImport", "glsl", b"GLSL.std.450")
    m.ins(m.head, "MemoryModel", 0, 1)
    m.ins(m.head, "EntryPoint", FRAGMENT, "main", b"main", "uv", "shade", "colour_out")
    m.ins(m.head, "ExecutionMode", "main", ORIGIN_UPPER_LEFT)
    n = m.notes
    m.ins(n, "Decorate", "uv", LOCATION, 0)
    m.ins(n, "Decorate", "shade", LOCATION, 1)
    m.ins(n, "Decorate", "colour_out", LOCATION, 0)
    m.ins(n, "Decorate", "picture", DESCRIPTOR_SET, 2)
    m.ins(n, "Decorate", "picture", BINDING, 0)
    m.ins(n, "Decorate", "paint", BLOCK)
    m.ins(n, "MemberDecorate", "paint", 0, OFFSET, 0)
    m.ins(n, "Decorate", "paint_var", DESCRIPTOR_SET, 3)
    m.ins(n, "Decorate", "paint_var", BINDING, 0)
    common_types(m)
    t = m.types
    m.ins(t, "TypeImage", "image", "float", 1, 0, 0, 0, 1, 0)
    m.ins(t, "TypeSampledImage", "sampled", "image")
    m.ins(t, "TypePointer", "p_sampled", UNIFORM_CONSTANT, "sampled")
    m.ins(t, "TypeStruct", "paint", "v4")
    m.ins(t, "TypePointer", "p_paint", UNIFORM, "paint")
    m.ins(t, "TypePointer", "p_u_v4", UNIFORM, "v4")
    m.ins(t, "TypePointer", "p_in_v2", INPUT, "v2")
    m.ins(t, "TypePointer", "p_in_f", INPUT, "float")
    m.ins(t, "TypePointer", "p_out_v4", OUTPUT, "v4")
    m.ins(t, "Variable", "p_sampled", "picture", UNIFORM_CONSTANT)
    m.ins(t, "Variable", "p_paint", "paint_var", UNIFORM)
    m.ins(t, "Variable", "p_in_v2", "uv", INPUT)
    m.ins(t, "Variable", "p_in_f", "shade", INPUT)
    m.ins(t, "Variable", "p_out_v4", "colour_out", OUTPUT)
    b = m.body
    m.ins(b, "Function", "void", "main", 0, "fn")
    m.ins(b, "Label", "entry")
    # vec4 c = texture(picture, uv) * colour;
    m.ins(b, "Load", "sampled", "pic", "picture")
    m.ins(b, "Load", "v2", "at", "uv")
    m.ins(b, "ImageSampleImplicitLod", "v4", "texel", "pic", "at")
    m.ins(b, "AccessChain", "p_u_v4", "colour_ptr", "paint_var", "i0")
    m.ins(b, "Load", "v4", "colour", "colour_ptr")
    m.ins(b, "FMul", "v4", "c", "texel", "colour")
    # colour_out = vec4(c.rgb * min(shade, 1.0), c.a);
    m.ins(b, "VectorShuffle", "v3", "rgb", "c", "c", 0, 1, 2)
    m.ins(b, "Load", "float", "light", "shade")
    m.ins(b, "ExtInst", "float", "light_at_most", "glsl", FMIN, "light", "f1")
    m.ins(b, "VectorTimesScalar", "v3", "lit_rgb", "rgb", "light_at_most")
    m.ins(b, "CompositeExtract", "float", "alpha", "c", 3)
    m.ins(b, "CompositeConstruct", "v4", "out", "lit_rgb", "alpha")
    m.ins(b, "Store", "colour_out", "out")
    m.ins(b, "Return")
    m.ins(b, "FunctionEnd")
    return m.binary()


def array(name, words):
    lines = ["inline constexpr std::uint32_t %s[] = {" % name]
    for i in range(0, len(words), 6):
        lines.append("    " + ", ".join("0x%08x" % w for w in words[i:i + 6]) + ",")
    lines.append("};")
    return "\n".join(lines)


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    out = os.path.join(root, "engine", "platform", "shaders", "mesh_shaders.h")
    text = "\n".join([
        "#pragma once",
        "// The mesh painter's shaders as SPIR-V (from mesh.vert and mesh.frag). Written by",
        "// tools/shaders/assemble_mesh_shaders.py or tools/shaders/compile_mesh_shaders.sh: do not edit.",
        "",
        "#include <cstdint>",
        "",
        "namespace starspeed::platform::shaders {",
        "// clang-format off",
        "",
        array("mesh_vertex", vertex()),
        "",
        array("mesh_fragment", fragment()),
        "",
        "// clang-format on",
        "} // namespace starspeed::platform::shaders",
        "",
    ])
    with open(out, "w") as f:
        f.write(text)
    print("wrote", os.path.normpath(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
