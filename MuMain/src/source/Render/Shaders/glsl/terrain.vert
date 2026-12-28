#version 330 core

layout(std140) uniform GlobalMatrices {
    mat4 u_View;
    mat4 u_Proj;
    mat4 u_Model;
    mat4 u_MVP;
    vec4 u_Time;
};

layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Light;
layout(location = 2) in float a_Alpha;

uniform float u_WaterMove;
uniform int   u_BaseIsWater;
uniform int   u_OverlayIsWater;

uniform vec2 u_BaseUVScale;
uniform vec2 u_OverlayUVScale;

out vec2 v_UVBase;
out vec2 v_UVOverlay;
out vec3 v_Light;
out float v_Alpha;

void main() {
    vec2 uvBase    = a_Pos.xy * u_BaseUVScale;
    vec2 uvOverlay = a_Pos.xy * u_OverlayUVScale;
    v_UVBase    = (u_BaseIsWater    == 1) ? uvBase    + vec2(u_WaterMove, 0.0) : uvBase;
    v_UVOverlay = (u_OverlayIsWater == 1) ? uvOverlay + vec2(u_WaterMove, 0.0) : uvOverlay;
    v_Light = a_Light;
    v_Alpha = a_Alpha;
    gl_Position = u_MVP * vec4(a_Pos, 1.0);
}
