// Minimal test-only stdafx.h stub for compiling PlanarShadowShader.cpp in isolation.
#pragma once

#include <cstddef>
#include <cstdint>

using GLenum     = unsigned int;
using GLboolean  = unsigned char;
using GLint      = int;
using GLuint     = unsigned int;
using GLsizei    = int;
using GLfloat    = float;
using GLchar     = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr   = std::ptrdiff_t;

constexpr GLenum    GL_VERTEX_SHADER         = 0x8B31;
constexpr GLenum    GL_FRAGMENT_SHADER       = 0x8B30;
constexpr GLenum    GL_COMPILE_STATUS        = 0x8B81;
constexpr GLenum    GL_LINK_STATUS           = 0x8B82;
constexpr GLuint    GL_INVALID_INDEX         = 0xFFFFFFFFu;
constexpr GLenum    GL_ARRAY_BUFFER          = 0x8892;
constexpr GLenum    GLenum_STREAM_DRAW       = 0x88E0;
constexpr GLenum    GL_STREAM_DRAW           = GLenum_STREAM_DRAW;
constexpr GLenum    GL_FLOAT                 = 0x1406;
constexpr GLboolean GL_FALSE                 = 0;
constexpr GLenum    GL_BLEND                 = 0x0BE2;
constexpr GLenum    GL_SRC_ALPHA             = 0x0302;
constexpr GLenum    GL_ONE_MINUS_SRC_ALPHA   = 0x0303;
constexpr GLenum    GL_POLYGON_OFFSET_FILL   = 0x8037;

void glEnable(GLenum cap);
void glDisable(GLenum cap);
void glBlendFunc(GLenum sfactor, GLenum dfactor);
void glPolygonOffset(GLfloat factor, GLfloat units);
