#!/usr/bin/env python3
"""Check the actual embedded BMD GLSL against scalar math on Mesa/EGL.

Run: python3 MuMain/tests/render/bmd_shader_transform_feedback.py
EGL without a suitable software/headless context is a skipped test (exit 77).
No Python dependencies, game assets, network, or window system are required.
"""

import ctypes as ct
import math
import os
from pathlib import Path
import re
import struct
import sys


class Unavailable(Exception):
    pass


GL_ARRAY_BUFFER = 0x8892
GL_UNIFORM_BUFFER = 0x8A11
GL_FEEDBACK_BUFFER = 0x8C8E
GL_INTERLEAVED_ATTRIBS = 0x8C8C
GL_RASTERIZER_DISCARD = 0x8C89
GL_STATIC_DRAW = 0x88E4
GL_STREAM_READ = 0x88E1
GL_FETCH_READ = 1
GL_INT = 0x1404
GL_FLOAT = 0x1406
GL_POINTS = 0
GL_VERTEX_SHADER = 0x8B31
GL_FRAGMENT_SHADER = 0x8B30
GL_COMPILE_STATUS = 0x8B81
GL_LINK_STATUS = 0x8B82
GL_NO_ERROR = 0

EGL_NONE = 0x3038
EGL_RENDERABLE_TYPE = 0x3040
EGL_SURFACE_TYPE = 0x3033
EGL_PBUFFER_BIT = 1
EGL_OPENGL_BIT = 8
EGL_OPENGL_ES3_BIT = 0x40
EGL_OPENGL_API = 0x30A2
EGL_OPENGL_ES_API = 0x30A0
EGL_CONTEXT_MAJOR = 0x3098
EGL_CONTEXT_MINOR = 0x30FB
EGL_CONTEXT_PROFILE_MASK = 0x30FD
EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT = 1
EGL_WIDTH = 0x3057
EGL_HEIGHT = 0x3056

PTR = ct.c_void_p
UINT = ct.c_uint
INT = ct.c_int
FLOAT = ct.c_float
SSIZE = ct.c_ssize_t
BOOL = ct.c_ubyte
STR = ct.c_char_p
IPTR = ct.POINTER(INT)
UPTR = ct.POINTER(UINT)
FPTR = ct.POINTER(FLOAT)
SPTR = ct.POINTER(STR)


def ints(*items):
    return (INT * len(items))(*items)


def floats(*items):
    return (FLOAT * len(items))(*items)


def symbol(lib, name, typ, *args):
    function = getattr(lib, name)
    function.restype = typ
    function.argtypes = args
    return function


class Context:
    def __init__(self, gles):
        self.gles = gles
        try:
            egl = ct.CDLL("libEGL.so.1")
        except OSError as exc:
            raise Unavailable(str(exc)) from exc

        self.get_proc = symbol(egl, "eglGetProcAddress", PTR, STR)
        self.make_current = symbol(egl, "eglMakeCurrent", UINT, PTR, PTR, PTR, PTR)
        self.destroy_surface = symbol(egl, "eglDestroySurface", UINT, PTR, PTR)
        self.destroy_context = symbol(egl, "eglDestroyContext", UINT, PTR, PTR)
        self.terminate = symbol(egl, "eglTerminate", UINT, PTR)

        egl_display = symbol(egl, "eglGetDisplay", PTR, PTR)
        egl_init = symbol(egl, "eglInitialize", UINT, PTR, IPTR, IPTR)
        egl_bind = symbol(egl, "eglBindAPI", UINT, UINT)
        egl_choose = symbol(egl, "eglChooseConfig", UINT, PTR, IPTR, ct.POINTER(PTR), INT, IPTR)
        egl_surface = symbol(egl, "eglCreatePbufferSurface", PTR, PTR, PTR, IPTR)
        egl_context = symbol(egl, "eglCreateContext", PTR, PTR, PTR, PTR, IPTR)

        display = egl_display(None)
        if not display or not egl_init(display, None, None):
            raise Unavailable("EGL could not initialize a headless display")

        self.display = display
        self.surface = None
        self.context = None
        try:
            api = EGL_OPENGL_ES_API if gles else EGL_OPENGL_API
            renderable = EGL_OPENGL_ES3_BIT if gles else EGL_OPENGL_BIT
            config_attrs = ints(EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, renderable, EGL_NONE)
            config, count = PTR(), INT()
            if not egl_bind(api) or not egl_choose(display, config_attrs, ct.byref(config), 1, ct.byref(count)) or not count.value:
                raise Unavailable("EGL config unavailable")

            self.surface = egl_surface(display, config, ints(EGL_WIDTH, 8, EGL_HEIGHT, 8, EGL_NONE))
            ctx_attrs = ints(EGL_CONTEXT_MAJOR, 3, EGL_NONE) if gles else ints(
                EGL_CONTEXT_MAJOR, 3, EGL_CONTEXT_MINOR, 3, EGL_CONTEXT_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE)
            self.context = egl_context(display, config, None, ctx_attrs)
            if not self.surface or not self.context or not self.make_current(display, self.surface, self.surface, self.context):
                raise Unavailable("EGL could not create a GL context")
        except BaseException:
            self.close()
            raise

    def close(self):
        self.make_current(self.display, None, None, None)
        if self.context:
            self.destroy_context(self.display, self.context)
        if self.surface:
            self.destroy_surface(self.display, self.surface)
        self.terminate(self.display)

    def proc(self, name, result, *args):
        address = self.get_proc(name.encode("ascii"))
        if not address:
            raise AssertionError(f"{name} is unavailable in the selected GL context")
        return ct.CFUNCTYPE(result, *args)(address)


class TransformFeedback:
    def __init__(self, context):
        self.gl = context
        f = context.proc
        self.create_shader = f("glCreateShader", UINT, UINT)
        self.source = f("glShaderSource", None, UINT, INT, SPTR, IPTR)
        self.compile = f("glCompileShader", None, UINT)
        self.shader_status = f("glGetShaderiv", None, UINT, UINT, IPTR)
        self.shader_log = f("glGetShaderInfoLog", None, UINT, INT, IPTR, PTR)
        self.create_program = f("glCreateProgram", UINT)
        self.attach = f("glAttachShader", None, UINT, UINT)
        self.varyings = f("glTransformFeedbackVaryings", None, UINT, INT, SPTR, UINT)
        self.link = f("glLinkProgram", None, UINT)
        self.program_status = f("glGetProgramiv", None, UINT, UINT, IPTR)
        self.program_log = f("glGetProgramInfoLog", None, UINT, INT, IPTR, PTR)
        self.use = f("glUseProgram", None, UINT)
        self.block_index = f("glGetUniformBlockIndex", UINT, UINT, STR)
        self.block_binding = f("glUniformBlockBinding", None, UINT, UINT, UINT)
        self.uniform_index = f("glGetUniformLocation", INT, UINT, STR)
        self.uniform_int = f("glUniform1i", None, INT, INT)
        self.uniform_float = f("glUniform1f", None, INT, FLOAT)
        self.uniform_vec3 = f("glUniform3fv", None, INT, INT, FPTR)
        self.uniform_mat4 = f("glUniformMatrix4fv", None, INT, INT, BOOL, FPTR)
        self.gen_buffers = f("glGenBuffers", None, INT, UPTR)
        self.bind_buffer = f("glBindBuffer", None, UINT, UINT)
        self.buffer_data = f("glBufferData", None, UINT, SSIZE, PTR, UINT)
        self.buffer_range = f("glBindBufferBase", None, UINT, UINT, UINT)
        self.gen_vao = f("glGenVertexArrays", None, INT, UPTR)
        self.bind_vao = f("glBindVertexArray", None, UINT)
        self.attrib = f("glVertexAttribPointer", None, UINT, INT, UINT, BOOL, INT, PTR)
        self.attrib_integer = f("glVertexAttribIPointer", None, UINT, INT, UINT, INT, PTR)
        self.attrib_enable = f("glEnableVertexAttribArray", None, UINT)
        self.attrib_disable = f("glDisableVertexAttribArray", None, UINT)
        self.begin = f("glBeginTransformFeedback", None, UINT)
        self.end = f("glEndTransformFeedback", None)
        self.draw = f("glDrawArrays", None, UINT, INT, INT)
        self.enable = f("glEnable", None, UINT)
        self.map = f("glMapBufferRange", PTR, UINT, SSIZE, SSIZE, UINT)
        self.unmap = f("glUnmapBuffer", BOOL, UINT)
        self.error = f("glGetError", UINT)
        self.buffers = (UINT * 4)()
        self.gen_buffers(len(self.buffers), self.buffers)
        self.vao = UINT()
        self.gen_vao(1, ct.byref(self.vao))
        self.bind_vao(self.vao)
        self.enable(GL_RASTERIZER_DISCARD)

    def validate(self, handle, enum, status_reader, log_reader):
        status = INT()
        status_reader(handle, enum, ct.byref(status))
        if not status.value:
            log = ct.create_string_buffer(4096)
            log_reader(handle, len(log), None, log)
            raise AssertionError(log.value.decode(errors="replace"))

    def program(self, file, names, varyings):
        prefix = "#version 300 es\nprecision highp float;\nprecision highp int;\n" if self.gl.gles else "#version 330 core\n"
        disk = Path(__file__).resolve().parents[2] / "src/source/Render/Shaders" / file
        source = disk.read_text(encoding="utf-8")
        program = self.create_program()
        for kind, name in zip((GL_VERTEX_SHADER, GL_FRAGMENT_SHADER), names):
            match = re.search(r'\b' + name + r'\s*=\s*MU_GLSL_SOURCE_PREFIX\s+R"\((.*?)\)";', source, re.S)
            assert match, f"Embedded shader not found: {name}"
            body = STR((prefix + match[1]).encode())
            shader = self.create_shader(kind)
            self.source(shader, 1, ct.byref(body), None)
            self.compile(shader)
            self.validate(shader, GL_COMPILE_STATUS, self.shader_status, self.shader_log)
            self.attach(program, shader)

        encoded = (STR * len(varyings))(*(name.encode() for name in varyings))
        self.varyings(program, len(encoded), encoded, GL_INTERLEAVED_ATTRIBS)
        self.link(program)
        self.validate(program, GL_LINK_STATUS, self.program_status, self.program_log)
        self.use(program)
        return program

    def use_ubo(self, program, name, binding, buffer, data):
        index = self.block_index(program, name.encode())
        assert index != 0xFFFFFFFF, name
        self.block_binding(program, index, binding)
        self.bind_buffer(GL_UNIFORM_BUFFER, buffer)
        self.buffer_data(GL_UNIFORM_BUFFER, len(data), data, GL_STATIC_DRAW)
        self.buffer_range(GL_UNIFORM_BUFFER, binding, buffer)

    def uniform(self, program, name, value):
        loc = self.uniform_index(program, name.encode())
        assert loc >= 0, name
        if isinstance(value, int):
            self.uniform_int(loc, value)
        elif isinstance(value, float):
            self.uniform_float(loc, value)
        elif len(value) == 3:
            self.uniform_vec3(loc, 1, floats(*value))
        else:
            self.uniform_mat4(loc, 1, False, floats(*value))

    def capture(self, data, count, stride, fields, feedback_floats):
        mesh, result = self.buffers[:2]
        self.bind_buffer(GL_ARRAY_BUFFER, mesh)
        self.buffer_data(GL_ARRAY_BUFFER, len(data), data, GL_STATIC_DRAW)
        for attr in range(6):
            self.attrib_disable(attr)
        for attr, size, offset, integer in fields:
            if integer:
                self.attrib_integer(attr, size, GL_INT, stride, offset)
            else:
                self.attrib(attr, size, GL_FLOAT, False, stride, offset)
            self.attrib_enable(attr)

        size = feedback_floats * count * 4
        self.bind_buffer(GL_FEEDBACK_BUFFER, result)
        self.buffer_data(GL_FEEDBACK_BUFFER, size, None, GL_STREAM_READ)
        self.buffer_range(GL_FEEDBACK_BUFFER, 0, result)
        self.begin(GL_POINTS)
        self.draw(GL_POINTS, 0, count)
        self.end()
        error = self.error()
        assert error == GL_NO_ERROR, f"GL error during transform feedback: 0x{error:x}"

        mapped = self.map(GL_FEEDBACK_BUFFER, 0, size, GL_FETCH_READ)
        assert mapped, "Transform feedback readback could not map"
        values = struct.unpack(f"={feedback_floats * count}f", ct.string_at(mapped, size))
        assert self.unmap(GL_FEEDBACK_BUFFER), "Transform feedback readback became invalid"
        return [values[i * feedback_floats : (i + 1) * feedback_floats] for i in range(count)]


IDENTITY = (1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1.)
BONE_IDENTITY = ((1., 0., 0., 0.), (0., 1., 0., 0.), (0., 0., 1., 0.))
BONES = [BONE_IDENTITY] * 200
BONES[0] = ((0.8, -0.6, 0., 13.), (0.6, 0.8, 0., -2.), (0., 0., 1., 9.))
BONES[1] = ((0., 0., -1., -7.), (0., 1., 0., 4.), (1., 0., 0., 3.))
PALETTE = struct.pack("=2400f", *(x for bone in BONES for row in bone for x in row))
SKIN_FIELDS = ((0, 3, 0, False), (1, 2, 12, False), (3, 3, 20, False), (4, 1, 32, True), (5, 1, 36, True))
PREPARED_FIELDS = (*SKIN_FIELDS[:3], (2, 4, 32, False))
ORIGIN = (0.37, -3.95, 0.06)
BODY_SCALE = 1.28
LIGHT = (0.21, -0.4, 0.8)
TINT = (0.23, 0.3, 0.61)
CHROME_WAVE, CHROME_WAVE_2, LIGHT_X, LIGHT_Y = 0.19, -0.17, 0.18, -0.82
SCROLL = (0.05, -0.32)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def valid_bone(index):
    return BONES[index] if 0 <= index < len(BONES) else BONES[0]


def cpu_pose(point, normal, node, normal_node, rest_scale, rotation_scale, body_scale, origin):
    transformed = [dot(row[:3], [value * rest_scale for value in point]) * rotation_scale + row[3]
                   for row in valid_bone(node)]
    world = [o + body_scale * x for o, x in zip(origin, transformed)]
    rotated = [dot(row[:3], normal) for row in valid_bone(normal_node)]
    return world, rotated


def expect(actual, base, context):
    error = max(abs(a - b) for a, b in zip(actual, base))
    assert len(actual) == len(base) and all(math.isfinite(x) for x in actual) and error < 1e-4, (
        f"{context}: error={error:.9g}\nactual={actual}\nbase={base}")
    return error


def bmd_flags(mode, use, chrome_variant, rest_scale, rotation_scale):
    data = bytearray(176)
    struct.pack_into("=16f", data, 0, *IDENTITY)
    struct.pack_into("=2i6f", data, 64, use, mode, *SCROLL, *ORIGIN, BODY_SCALE)
    struct.pack_into("=4fifff", data, 96, CHROME_WAVE, CHROME_WAVE_2, LIGHT_X, LIGHT_Y, chrome_variant,
                     0.18, 0.61, -1.)
    struct.pack_into("=3fi", data, 128, *LIGHT, 1)
    struct.pack_into("=4f", data, 144, *TINT, rest_scale)
    struct.pack_into("=4f", data, 160, 1., 1., 1., rotation_scale)
    return bytes(data)


def prepared_color(normal):
    lighting = max(dot(normal, LIGHT) * .8 + .4, .2)
    return tuple(c * lighting for c in TINT) + (.61,)


def material_expected(mode, variant, uv, normal):
    x, y, z = normal
    plain = (z * .5 + CHROME_WAVE, y * .5 + CHROME_WAVE * 2.)
    second = ((z + x) * .8 + CHROME_WAVE_2 * 2., y + x + CHROME_WAVE_2 * 3.)
    sweep_dot = dot(normal, (LIGHT_X, LIGHT_Y, 1.))
    fourth = (sweep_dot + (y * .5 + LIGHT_Y * 3.), 1. - sweep_dot - (z * .5 + CHROME_WAVE * 3.))
    combined = uv

    if mode == 3:
        directional = dot(normal, (0., -0.1, -0.8))
        paired = (z + x) * .8 + CHROME_WAVE_2 * 2.
        timed = (z + x) * .8 + .18
        combined = {
            0: plain, 1: second, 2: (directional, 1. - directional),
            3: (sweep_dot + (y * 3. + LIGHT_Y * 5.), 1. - sweep_dot - (z * 2.5 + CHROME_WAVE)),
            4: (paired, paired), 5: (timed, timed), 6: (z * .5 + .2, y * .5 + .5),
            7: (fourth[0] + SCROLL[0], fourth[1] + SCROLL[1]),
            8: (x * uv[0] + SCROLL[0], y * uv[1] + SCROLL[1]),
        }[variant]
    elif mode == 0 or mode >= 4:
        combined = tuple(v + scroll for v, scroll in zip(uv, SCROLL))

    color = prepared_color(normal)
    static_chrome = (x * .5 + .5, y * .5 + .5) if mode >= 5 else (.5, .5)
    second_chrome = fourth if mode == 7 else second if mode == 6 else (0., 0.)
    return (*combined, *color, *(plain if mode >= 3 else uv), *static_chrome, *second_chrome)


def test_bmd(gl):
    outs = ("gl_Position", "v_UV", "v_Color", "v_ChromeUV", "v_ChromeUVStatic", "v_ChromeUV2")
    program = gl.program("BMDMeshShader.cpp", ("g_szBMDMeshVert", "g_szBMDMeshFrag"), outs)
    flags, bones = gl.buffers[2:]
    gl.use_ubo(program, "BoneMatrices", 2, bones, PALETTE)

    fixture = (
        ((3.2, -4.2, 7.2), (0.33, 0.76), (0.15, -0.44, 1.65), 0, 1),
        ((1.9, 1.5, -1.3), (0.67, 0.14), (0.63, 0.21, 1.54), 1, 0),
        ((8.4, -2.2, 1.7), (0.52, 0.49), (0., 0., 0.), 199, 199),
        ((-1., -3., 4.), (0.89, 0.16), (0.19, 1.3, 0.65), -1, 200),
    )
    static_vertices = b"".join(struct.pack("=8f2i", *p, *uv, *n, node, nn) for p, uv, n, node, nn in fixture)
    modes = [(0, 0), (2, 0), *( (3, variant) for variant in range(9) ), *( (mode, 0) for mode in range(4, 8) )]
    worst = 0.
    for rest_scale, rotation_scale in ((0.73, 1.), (1., 1.2)):
        scalars = [cpu_pose(p, n, node, nn, rest_scale, rotation_scale, BODY_SCALE, ORIGIN)
                   for p, _, n, node, nn in fixture]
        prepared = b"".join(struct.pack("=12f", *world, *uv, *normal, *prepared_color(normal))
                            for (_, uv, _, _, _), (world, normal) in zip(fixture, scalars))
        for mode, variant in modes:
            gl.use_ubo(program, "BMDFlags", 6, flags, bmd_flags(mode, 1, variant, rest_scale, rotation_scale))
            output = gl.capture(static_vertices, len(fixture), 40, SKIN_FIELDS, 16)
            gl.use_ubo(program, "BMDFlags", 6, flags, bmd_flags(mode, 2, variant, rest_scale, rotation_scale))
            reference = gl.capture(prepared, len(fixture), 48, PREPARED_FIELDS, 16)
            for (_, uv, _, _, _), (world, normal), gpu, cpu in zip(fixture, scalars, output, reference):
                expected = (*world, 1., *material_expected(mode, variant, uv, normal))
                tag = f"skin/normal/material mode={mode}, chrome={variant}"
                worst = max(worst, expect(gpu, expected, tag), expect(cpu, expected, tag), expect(gpu, cpu, tag))
    return worst


def test_shadow(gl):
    program = gl.program("PlanarShadowShader.cpp", ("g_szPlanarVert", "g_szPlanarFrag"), ("gl_Position",))
    gl.use_ubo(program, "BoneMatrices", 2, gl.buffers[3], PALETTE)
    skin_origin = (1.5, 1.75, 1.)
    shadow_origin = (0.2, 0.15, 0.7)
    body_scale, rest_scale, rotation_scale = 1.25, 0.8, 1.
    sx, sy = 2500., 4000.
    common = {"u_BodyOrigin": shadow_origin, "u_MVP": IDENTITY, "u_Sx": sx, "u_Sy": sy,
              "u_SkinOrigin": skin_origin, "u_SkinScale": body_scale, "u_RestScale": rest_scale,
              "u_RotationScale": rotation_scale}
    for key, value in common.items():
        gl.uniform(program, key, value)

    fixture = (((2.4, 3.3, 7.), 0), ((-7., 3.1, 4.), 1), ((2., 2., 3999.7), 199),
               ((-1., 1., 4000.2), 199), ((4., 1., 3990.), 199), ((5., 1., 4005.), 199),
               ((3., 4., math.inf), 199))
    static = b"".join(struct.pack("=8fi", *p, 0., 0., 0., 0., 0., node) for p, node in fixture)
    original = []
    for point, node in fixture:
        if any(not math.isfinite(x) for x in point):
            original.append(point)
        else:
            original.append(cpu_pose(point, (0.,)*3, node, 0, rest_scale, rotation_scale, body_scale, skin_origin)[0])
    prepared = b"".join(struct.pack("=3f", *p) for p in original)

    def project(point):
        if any(not math.isfinite(x) for x in point):
            return 0., 0., 2., 1.
        rel_x = point[0] - shadow_origin[0]
        rel_z = point[2] - shadow_origin[2]
        denom = rel_z - sy
        candidate = rel_z / denom if abs(denom) > .001 else 0.
        ratio = candidate if abs(candidate) <= 8. else 0.
        return point[0] + ratio * (rel_x + sx), point[1], shadow_origin[2] + 5., 1.

    gl.uniform(program, "u_UseGPUSkin", 1)
    gpu = gl.capture(static, len(fixture), 36, ((0, 3, 0, False), (4, 1, 32, True)), 4)
    gl.uniform(program, "u_UseGPUSkin", 0)
    cpu = gl.capture(prepared, len(fixture), 12, ((0, 3, 0, False),), 4)
    return max(expect(vertex, project(point), "planar shadow guard")
               for group in (gpu, cpu) for vertex, point in zip(group, original))


def main():
    os.environ.setdefault("EGL_PLATFORM", "surfaceless")
    os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
    tested = 0
    for gles in (False, True):
        profile = "GLES 3" if gles else "OpenGL 3.3"
        try:
            context = Context(gles)
        except Unavailable as exc:
            print(f"{profile} unavailable: {exc}")
            continue
        try:
            gl = TransformFeedback(context)
            print(f"{profile}: worst vertex/UV/color error {test_bmd(gl):.9g}; "
                  f"worst planar-shadow error {test_shadow(gl):.9g}")
            tested += 1
        finally:
            context.close()
    if not tested:
        return 77
    return 0


if __name__ == "__main__":
    sys.exit(main())
