#pragma once

#include <cstddef>
#include <cstdint>

using GLuint     = unsigned int;
using GLint      = int;
using GLenum     = unsigned int;
using GLsizei    = int;
using GLboolean  = unsigned char;
using GLfloat    = float;
using GLchar     = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr   = std::ptrdiff_t;

inline constexpr GLboolean GL_FALSE               = 0;
inline constexpr GLenum    GL_VERTEX_SHADER       = 0x8B31;
inline constexpr GLenum    GL_FRAGMENT_SHADER     = 0x8B30;
inline constexpr GLenum    GL_COMPILE_STATUS      = 0x8B81;
inline constexpr GLenum    GL_LINK_STATUS         = 0x8B82;
inline constexpr GLuint    GL_INVALID_INDEX       = 0xFFFFFFFFu;
inline constexpr GLenum    GL_ARRAY_BUFFER        = 0x8892;
inline constexpr GLenum    GL_STREAM_DRAW         = 0x88E0;
inline constexpr GLenum    GL_FLOAT               = 0x1406;
inline constexpr GLenum    GL_BLEND               = 0x0BE2;
inline constexpr GLenum    GL_SRC_ALPHA           = 0x0302;
inline constexpr GLenum    GL_ONE_MINUS_SRC_ALPHA = 0x0303;
inline constexpr GLenum    GL_POLYGON_OFFSET_FILL = 0x8037;

void glEnable(GLenum cap);
void glDisable(GLenum cap);
void glBlendFunc(GLenum sfactor, GLenum dfactor);
void glPolygonOffset(GLfloat factor, GLfloat units);
