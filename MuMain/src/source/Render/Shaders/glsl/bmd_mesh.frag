#version 330 core
// Desktop reference for BMDMeshShader.cpp's embedded shader.
uniform sampler2D u_Tex;
uniform sampler2D u_ChromeTex1;   // RenderMode 4+ only
uniform sampler2D u_MetalTex;     // RenderMode 5+ only
uniform sampler2D u_ChromeTex2;   // RenderMode 6 only

// GLS-09: same BMDFlags block as the vertex shader (identical layout required in every
// stage that uses it). Only u_RenderMode, u_AlphaRef, and u_SpecularTint are read here;
// the rest are simply unused in this stage.
layout(std140) uniform BMDFlags {
    mat4  u_MVPDraw;
    int   u_UseGPUSkin;
    int   u_RenderMode;
    float u_WaveOffsetU;
    float u_WaveOffsetV;
    vec3  u_BodyOrigin;
    float u_BodyScale;
    float u_ChromeWave;
    float u_ChromeWave2;
    vec2  u_ChromeLightVec;
    int   u_ChromeVariant;
    float u_ChromeTimeTerm;
    float u_Alpha;
    // Fixed-function alpha test threshold (DXP-01), mirrored from glAlphaFunc/GL_ALPHA_TEST state.
    // -1.0 means alpha test is disabled (no discard); otherwise the GL_GREATER reference value.
    float u_AlphaRef;
    vec3  u_LightDir;
    int   u_LightEnable;
    vec3  u_BodyLight;
    float u_RestScale;
    vec3  u_SpecularTint; // RenderMode 4+ only
    float u_RotationScale;
};

in vec2 v_UV;
in vec4 v_Color;
in vec2 v_ChromeUV;
in vec2 v_ChromeUVStatic;
in vec2 v_ChromeUV2;

out vec4 fragColor;

void main() {
    // Clamp v_Color to [0, 1] to match FFP vertex color clamping.
    // In fixed-function, glColor3fv(val) is clamped per-vertex BEFORE GL_MODULATE
    // texture multiply. Without this clamp, LightTransform values > 1.0 (which occur
    // near dynamic lights like power slash) cause over-saturation: texture(0.5)*color(2.0)=1.0
    // (white) instead of the correct texture(0.5)*clamped(1.0)=0.5 (grey).
    vec4 c = clamp(v_Color, 0.0, 1.0);

    if (u_RenderMode == 2) {
        // RENDER_BRIGHT: solid vertex color, no texture (matches FFP DisableTexture path)
        fragColor = c;
    } else if (u_RenderMode == 4) {
        // Item specular tier 1 (SHADER_VARIANT_CHROME_1), ported from ItemSpecularShader's V1:
        //   gl_FragColor = base.rgb * u_BodyLight + chrome1.rgb * u_SpecularTint
        // `c` (clamped vertex color) stands in for u_BodyLight — the color VBO already carries
        // the correct BodyLight-scaled per-vertex lighting, same as every other render mode here.
        vec4 base    = texture(u_Tex, v_UV);
        vec4 chrome1 = texture(u_ChromeTex1, v_ChromeUV);
        fragColor = vec4(base.rgb * c.rgb + chrome1.rgb * u_SpecularTint, base.a * c.a);
    } else if (u_RenderMode == 5) {
        // Item specular tier 2 (SHADER_VARIANT_CHROME_METAL), ported from ItemSpecularShader's V2:
        //   gl_FragColor = base.rgb * u_BodyLight + (chrome1.rgb + metal.rgb * 1.8) * u_SpecularTint
        // Chrome1 keeps the animated v_ChromeUV (same "water ripple" UV as mode 4); Metal uses the
        // static v_ChromeUVStatic MatCap projection — matches CItemSpecularShader::Begin()'s texture/
        // texcoord pairing for SHADER_VARIANT_CHROME_METAL exactly.
        vec4 base    = texture(u_Tex, v_UV);
        vec4 chrome1 = texture(u_ChromeTex1, v_ChromeUV);
        vec4 metal   = texture(u_MetalTex, v_ChromeUVStatic);
        fragColor = vec4(base.rgb * c.rgb + (chrome1.rgb + metal.rgb * 1.8) * u_SpecularTint, base.a * c.a);
    } else if (u_RenderMode == 6) {
        // Item specular tier 3 (SHADER_VARIANT_FULL_SPECULAR_V1), ported from ItemSpecularShader's V3:
        //   gl_FragColor = base.rgb*u_BodyLight + chrome2.rgb*u_BodyLight + (metal.rgb+chrome1.rgb)*u_SpecularTint
        // Chrome2 (animated sweep) is scene-light tinted like the base; Metal + Chrome1 (both static
        // MatCap UV here, unlike mode 4/5's animated Chrome1) are per-item tinted.
        vec4 base    = texture(u_Tex, v_UV);
        vec4 chrome2 = texture(u_ChromeTex2, v_ChromeUV2);
        vec4 metal   = texture(u_MetalTex, v_ChromeUVStatic);
        vec4 chrome1 = texture(u_ChromeTex1, v_ChromeUVStatic);
        fragColor = vec4((base.rgb + chrome2.rgb) * c.rgb + (metal.rgb + chrome1.rgb) * u_SpecularTint, base.a * c.a);
    } else if (u_RenderMode == 7) {
        // Item specular tier 4 (SHADER_VARIANT_FULL_SPECULAR_V2), ported from ItemSpecularShader's V4.
        // Textually identical blend formula to mode 6 (FULL_SPECULAR_V1) — only the animated Chrome2
        // UV formula differs (RENDER_CHROME4 vs RENDER_CHROME2), already selected into v_ChromeUV2 by
        // the vertex shader based on u_RenderMode.
        vec4 base    = texture(u_Tex, v_UV);
        vec4 chrome2 = texture(u_ChromeTex2, v_ChromeUV2);
        vec4 metal   = texture(u_MetalTex, v_ChromeUVStatic);
        vec4 chrome1 = texture(u_ChromeTex1, v_ChromeUVStatic);
        fragColor = vec4((base.rgb + chrome2.rgb) * c.rgb + (metal.rgb + chrome1.rgb) * u_SpecularTint, base.a * c.a);
    } else {
        // RENDER_TEXTURE / RENDER_CHROME: texture modulated by clamped vertex color
        fragColor = texture(u_Tex, v_UV) * c;
    }
    if (fragColor.a < 0.01) discard;
    // <= matches GL_GREATER exactly (fixed-function alpha test passes when a > ref). Kept as an
    // additional, separate test from the 0.01 line above: that one also fires in blend modes
    // (where alpha test is off, u_AlphaRef < 0) and must keep firing there unchanged.
    if (u_AlphaRef >= 0.0 && fragColor.a <= u_AlphaRef) discard;
}
