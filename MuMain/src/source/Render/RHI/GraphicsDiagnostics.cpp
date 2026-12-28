// Read-only renderer diagnostics: the file logger does not own GL or an RHI device.
#include "stdafx.h"
#include "Render/RHI/GraphicsDiagnostics.h"
#include "Render/RHI/RHI.h"

namespace
{
const char* SafeGLString(GLenum name)
{
    const GLubyte* str = glGetString(name);
    return str != nullptr ? reinterpret_cast<const char*>(str) : "<unavailable>";
}
}  // namespace

void Render::Diagnostics::WriteGraphics(CErrorReport& report)
{
    report.Write(L"<OpenGL information>\r\n");
    // GL strings are narrow; preserve the crash log's established %hs formatting.
    report.Write(L"Vendor\t\t: %hs\r\n", SafeGLString(GL_VENDOR));
    report.Write(L"Render\t\t: %hs\r\n", SafeGLString(GL_RENDERER));
    report.Write(L"OpenGL version\t: %hs\r\n", SafeGLString(GL_VERSION));
    GLint iResult[2] = {0, 0};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, iResult);
    report.Write(L"Max Texture size\t: %d x %d\r\n", iResult[0], iResult[0]);
    iResult[0] = 0;
    iResult[1] = 0;
    glGetIntegerv(GL_MAX_VIEWPORT_DIMS, iResult);
    report.Write(L"Max Viewport size\t: %d x %d\r\n", iResult[0], iResult[1]);

    // GLP-08: resolved context version + capability probe -- this is the deliverable a remote
    // user's log needs to be actionable, and what GLP-09/15/22 will branch on.
    GLint maxVertexUniformBlocks = 0;
    glGetIntegerv(GL_MAX_VERTEX_UNIFORM_BLOCKS, &maxVertexUniformBlocks);
    report.Write(L"Max Vertex Uniform Blocks\t: %d\r\n", maxVertexUniformBlocks);

    const RHI::Caps& caps = RHI::GetCaps();
    report.Write(L"GL context\t: %d.%d\r\n", caps.glMajor, caps.glMinor);
    report.Write(L"Caps.bufferStorage\t: %d\r\n", caps.bufferStorage ? 1 : 0);
    report.Write(L"Caps.vertexAttribBinding\t: %d\r\n", caps.vertexAttribBinding ? 1 : 0);
    report.Write(L"Caps.programBinary\t: %d\r\n", caps.programBinary ? 1 : 0);
    report.Write(L"Caps.timerQuery\t: %d\r\n", caps.timerQuery ? 1 : 0);
    report.Write(L"Caps.uboOffsetAlignment\t: %d\r\n", caps.uboOffsetAlignment);
    report.Write(L"Caps.maxUniformBlockSize\t: %d\r\n", caps.maxUniformBlockSize);
}
