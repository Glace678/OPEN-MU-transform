// Minimal test-only SDL3 stub for compiling PlanarShadowShader.cpp in isolation.
#pragma once

using SDL_FunctionPointer = void (*)();

SDL_FunctionPointer SDL_GL_GetProcAddress(const char* name);
