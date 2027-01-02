// Minimal test-only BindState stub for compiling PlanarShadowShader.cpp in isolation.
#pragma once

#include "stdafx.h"

void BindVAO(GLuint vao);
void InvalidateVAOCache();
void BindProgram(GLuint program);
void InvalidateProgramCache();
