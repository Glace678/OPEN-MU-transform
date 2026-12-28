#version 330 core

in vec2 v_UVBase;
in vec2 v_UVOverlay;
in vec3 v_Light;
in float v_Alpha;

uniform sampler2D u_BaseTex;
uniform sampler2D u_OverlayTex;
uniform float u_AlphaRef;

out vec4 FragColor;

layout(std140) uniform SceneData {
    vec4  u_FogColor;
    float u_FogStart;
    float u_FogEnd;
    float u_FogEnabled;
    float u_ScenePadding;
};

void main() {
    vec4 texBase = texture(u_BaseTex, v_UVBase);
    vec4 texOverlay = texture(u_OverlayTex, v_UVOverlay);
    vec4 blendedTex = mix(texBase, texOverlay, clamp(v_Alpha, 0.0, 1.0));

    if (u_AlphaRef >= 0.0 && blendedTex.a <= u_AlphaRef) discard;

    vec3 color = blendedTex.rgb * v_Light;
    if (u_FogEnabled > 0.5) {
        float depth = gl_FragCoord.z / gl_FragCoord.w;
        float fogSpan = max(u_FogEnd - u_FogStart, 0.0001);
        float fogFactor = clamp((u_FogEnd - depth) / fogSpan, 0.0, 1.0);
        color = mix(u_FogColor.rgb, color, fogFactor);
    }

    FragColor = vec4(color, blendedTex.a);
}