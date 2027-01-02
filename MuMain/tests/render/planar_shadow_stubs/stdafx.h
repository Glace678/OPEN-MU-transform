#pragma once

#include <cstddef>
#include <cstdint>

using GLuint     = unsigned int;
using GLint      = int;
using GLenum     = unsigned int;
using GLsizei    = int;
using GLfloat    = float;
using GLchar     = char;
using GLboolean  = unsigned char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr   = std::ptrdiff_t;

constexpr GLboolean GL_FALSE               = 0;
constexpr GLenum    GL_VERTEX_SHADER       = 0x8B31;
constexpr GLenum    GL_FRAGMENT_SHADER     = 0x8B30;
constexpr GLenum    GL_COMPILE_STATUS      = 0x8B81;
constexpr GLenum    GL_LINK_STATUS         = 0x8B82;
constexpr GLuint    GL_INVALID_INDEX       = 0xFFFFFFFFu;
constexpr GLenum    GL_ARRAY_BUFFER        = 0x8892;
constexpr GLenum    GL_STREAM_DRAW         = 0x88E0;
constexpr GLenum    GL_FLOAT               = 0x1406;
constexpr GLenum    GL_BLEND               = 0x0BE2;
constexpr GLenum    GL_POLYGON_OFFSET_FILL = 0x8037;
constexpr GLenum    GL_ONE                 = 1;
constexpr GLenum    GL_SRC_ALPHA           = 0x0302;
constexpr GLenum    GL_ONE_MINUS_SRC_ALPHA = 0x0303;

void glEnable(GLenum cap);
void glDisable(GLenum cap);
void glPolygonOffset(GLfloat factor, GLfloat units);
void glBlendFunc(GLenum sfactor, GLenum dfactor);
