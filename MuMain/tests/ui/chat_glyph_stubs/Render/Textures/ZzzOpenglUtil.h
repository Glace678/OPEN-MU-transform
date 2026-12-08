// Purpose: Viewport and quad-submission stubs for ChatGlyphPainter unit tests.
// Entry points: RenderBitmap, RenderColor, EndRenderColor, EnableAlphaTest, EnableAlphaBlend3.
// Collaborators: ChatGlyphPainter.cpp and ChatGlyphPainterFlushTests.cpp.
// Invariant: Records queued quads so tests can verify flush ordering around atlas mutations.
#pragma once

extern unsigned int WindowWidth;
extern unsigned int WindowHeight;
extern float g_fScreenRate_x;
extern float g_fScreenRate_y;

void EnableAlphaTest();
void EnableAlphaBlend3();
void RenderColor(float x, float y, float width, float height, float alpha = 0.f, int flag = 0);
void EndRenderColor();
void RenderBitmap(int texture, float x, float y, float width, float height, float u = 0.f, float v = 0.f,
                  float uWidth = 1.f, float vHeight = 1.f, bool scale = true, bool startScale = true,
                  float alpha = 0.f);
