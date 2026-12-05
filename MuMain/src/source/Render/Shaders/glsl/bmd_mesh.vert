#version 330 core
// Desktop reference for BMDMeshShader.cpp's embedded shader.
layout(std140) uniform GlobalMatrices {
    mat4 u_View;
    mat4 u_Proj;
    mat4 u_Model;
    mat4 u_MVP;
    vec4 u_Time;
};

// Bone matrix palette UBO at binding slot 2. GLP-11: 3x vec4 affine rows per bone, not mat4 --
// std140 pads a vec4 array to 16-byte stride, which vec4 already is, so this array is tight.
// Row i of bone b is u_Bones[b*3+i]; reconstructed via dot products in main(), not a mat3/mat4
// constructor (see the comment at the reconstruction site for why).
layout(std140) uniform BoneMatrices {
    vec4 u_Bones[600]; // 3 rows per bone, 200 bones
};

layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;
layout(location = 3) in vec3 a_Normal;
layout(location = 4) in int  a_BoneIndex;
layout(location = 5) in int  a_NormalBoneIndex;

// GLS-09: all non-sampler uniforms consolidated into one std140 UBO (binding slot 6).
// Field order/offsets match BMDMeshShader.h's BMDFlagsCB byte-for-byte (176 bytes) —
// don't reorder without updating that struct too.
layout(std140) uniform BMDFlags {
    mat4  u_MVPDraw;     // per-draw MVP from current GL matrix state
    int   u_UseGPUSkin;  // 1: rest pose + bone palette, 2: CPU-deformed position and normal, 0: precolored
    int   u_RenderMode;
    float u_WaveOffsetU;
    float u_WaveOffsetV;
    vec3  u_BodyOrigin;  // world-space placement of model root (applied after bone transform)
    float u_BodyScale;   // uniform body scale (applied after bone transform)
    float u_ChromeWave;  // RenderMode 3/4/5: CPU-computed wave term (see BMD::RenderMesh's `wave`)
    float u_ChromeWave2; // RenderMode 3 (variant 1/4) / 6: CPU-computed wave term for the RENDER_CHROME2/6 UV formulas (Wave2s)
    vec2  u_ChromeLightVec; // RenderMode 3 (variant 3) / 7: CPU-computed light vector xy for the RENDER_CHROME5/CHROME4 UV formulas (Lp; z is always 1.0)
    // Legacy chrome modes in order: plain, CHROME2, CHROME3, CHROME5, CHROME6,
    // CHROME7, METAL, CHROME4, OIL. CHROME4/OIL additionally use explicit UV scroll offsets.
    int   u_ChromeVariant;
    float u_ChromeTimeTerm; // RenderMode 3, variant 5 (CHROME7): CPU-computed WorldTime*0.00006 term
    float u_Alpha;
    float u_AlphaRef; // fragment-only; occupies the slot between u_Alpha and u_LightDir per BMDFlagsCB
    // DXP-20 increment 1: per-vertex lighting moved from BMD::Transform()'s CPU IntensityTransform loop
    // into the u_UseGPUSkin==1 path here. u_LightDir is Transform()'s per-body LightPosition vector;
    // u_BodyLight/u_LightEnable replicate RenderMesh()'s useLight/BodyLight exactly.
    vec3  u_LightDir;
    int   u_LightEnable;
    vec3  u_BodyLight;
    float u_RestScale;
    vec3  u_SpecularTint; // RenderMode 4+ only
    float u_RotationScale;
};

out vec2 v_UV;
out vec4 v_Color;
out vec2 v_ChromeUV;
// RenderMode 5+ (item specular tier 2+, CHROME_METAL/FULL_SPECULAR): static MatCap UV, ported 1:1
// from ZzzBMD.cpp's CPU g_chrome_static[] formula (n.xy*0.5+0.5 — no wave/time term, unlike
// v_ChromeUV). Default value covers the u_UseGPUSkin==0 branch, which these item-specular modes
// never take in practice.
out vec2 v_ChromeUVStatic;
// RenderMode 6 (item specular tier 3, FULL_SPECULAR_V1): animated UV, ported 1:1 from ZzzBMD.cpp's
// CPU g_chrome[] RENDER_CHROME2 formula — a different animated-UV formula from v_ChromeUV's default
// RENDER_CHROME one, driven by u_ChromeWave2 (Wave2s) instead of u_ChromeWave.
out vec2 v_ChromeUV2;

vec2 Chrome2UV(vec3 normal) {
    return vec2((normal.z + normal.x) * 0.8 + u_ChromeWave2 * 2.0,
                (normal.y + normal.x) + u_ChromeWave2 * 3.0);
}

vec2 Chrome4UV(vec3 normal) {
    float d = dot(normal, vec3(u_ChromeLightVec, 1.0));
    return vec2(d + (normal.y * 0.5 + u_ChromeLightVec.y * 3.0),
                (1.0 - d) - (normal.z * 0.5 + u_ChromeWave * 3.0));
}

void main() {
    vec3 skinnedNormal = a_Normal;
    vec2 chromeUV = a_UV;
    vec4 gpuSkinColor = a_Color;
    v_ChromeUVStatic = vec2(0.5);
    v_ChromeUV2 = vec2(0.0);
    vec3 worldPos = a_Pos;
    if (u_UseGPUSkin == 1) {
        int bone = (a_BoneIndex >= 0 && a_BoneIndex < 200 ? a_BoneIndex : 0) * 3;
        vec4 r0 = u_Bones[bone + 0];
        vec4 r1 = u_Bones[bone + 1];
        vec4 r2 = u_Bones[bone + 2];
        vec3 rest = a_Pos * u_RestScale;
        vec3 bonePos = vec3(dot(r0.xyz, rest), dot(r1.xyz, rest), dot(r2.xyz, rest))
                     * u_RotationScale + vec3(r0.w, r1.w, r2.w);
        worldPos = u_BodyOrigin + u_BodyScale * bonePos;

        // Normals have their own BMD node, independent of a linked position's node.
        // The reference CPU path rotates but never normalizes them.
        if (u_LightEnable != 0 || u_RenderMode >= 3) {
            int normalBone = (a_NormalBoneIndex >= 0 && a_NormalBoneIndex < 200 ? a_NormalBoneIndex : 0) * 3;
            skinnedNormal = vec3(dot(u_Bones[normalBone + 0].xyz, a_Normal),
                                 dot(u_Bones[normalBone + 1].xyz, a_Normal),
                                 dot(u_Bones[normalBone + 2].xyz, a_Normal));
        }
    }
    gl_Position = u_MVPDraw * vec4(worldPos, 1.0);
    if (u_UseGPUSkin == 1) {
        // Same scalar lighting as the CPU-prepared vertex path; no upper clamp
        // until the fragment step to preserve interpolation of bright values.
        float lum = u_LightEnable == 1 ? max(dot(skinnedNormal, u_LightDir) * 0.8 + 0.4, 0.2) : 1.0;
        gpuSkinColor = vec4(u_BodyLight * lum, u_Alpha);
    }
    if (u_UseGPUSkin != 0) {
        if (u_RenderMode >= 3)
            chromeUV = vec2(skinnedNormal.z * 0.5 + u_ChromeWave, skinnedNormal.y * 0.5 + u_ChromeWave * 2.0);
        if (u_RenderMode >= 5)
            v_ChromeUVStatic = skinnedNormal.xy * 0.5 + 0.5;
        if (u_RenderMode == 7)
            v_ChromeUV2 = Chrome4UV(skinnedNormal);
        else if (u_RenderMode == 6)
            v_ChromeUV2 = Chrome2UV(skinnedNormal);
    }
    v_Color = gpuSkinColor;
    v_ChromeUV = chromeUV;
    if (u_RenderMode == 0 || u_RenderMode >= 4) {
        v_UV = a_UV + vec2(u_WaveOffsetU, u_WaveOffsetV);
    } else if (u_RenderMode == 3) {
        // Chrome-family meshes: chrome UV replaces the base UV entirely. u_ChromeVariant selects
        // which of the 7 CPU g_chrome[] formulas this draw corresponds to (see uniform comment above).
        if (u_ChromeVariant == 1) {
            v_UV = Chrome2UV(skinnedNormal);
        } else if (u_ChromeVariant == 2) {
            // RENDER_CHROME3: g_chrome[0]=dot(n,LightVector); g_chrome[1]=1-dot(n,LightVector)
            // LightVector is ZzzBMD.cpp's file-static vec3_t{0,-0.1,-0.8} — never modified anywhere,
            // safe to inline as a constant.
            float d = dot(skinnedNormal, vec3(0.0, -0.1, -0.8));
            v_UV = vec2(d, 1.0 - d);
        } else if (u_ChromeVariant == 3) {
            // RENDER_CHROME5: g_chrome[0]=dot(n,L)+n.y*3+L.y*5; g_chrome[1]=(1-dot(n,L))-n.z*2.5-wave*1
            vec3 L = vec3(u_ChromeLightVec, 1.0);
            float d = dot(skinnedNormal, L);
            v_UV = vec2(d + (skinnedNormal.y * 3.0 + u_ChromeLightVec.y * 5.0),
                        (1.0 - d) - (skinnedNormal.z * 2.5 + u_ChromeWave));
        } else if (u_ChromeVariant == 4) {
            // RENDER_CHROME6: g_chrome[0]=g_chrome[1]=(n.z+n.x)*0.8+Wave2*2
            float t = (skinnedNormal.z + skinnedNormal.x) * 0.8 + u_ChromeWave2 * 2.0;
            v_UV = vec2(t, t);
        } else if (u_ChromeVariant == 5) {
            // RENDER_CHROME7: g_chrome[0]=g_chrome[1]=(n.z+n.x)*0.8+WorldTime*0.00006
            float t = (skinnedNormal.z + skinnedNormal.x) * 0.8 + u_ChromeTimeTerm;
            v_UV = vec2(t, t);
        } else if (u_ChromeVariant == 6) {
            // RENDER_METAL / unmatched: g_chrome[0]=n.z*0.5+0.2; g_chrome[1]=n.y*0.5+0.5
            v_UV = vec2(skinnedNormal.z * 0.5 + 0.2, skinnedNormal.y * 0.5 + 0.5);
        } else if (u_ChromeVariant == 7) {
            v_UV = Chrome4UV(skinnedNormal) + vec2(u_WaveOffsetU, u_WaveOffsetV);
        } else if (u_ChromeVariant == 8) {
            v_UV = skinnedNormal.xy * a_UV + vec2(u_WaveOffsetU, u_WaveOffsetV);
        } else {
            // Plain RENDER_CHROME.
            v_UV = chromeUV;
        }
    } else {
        v_UV = a_UV;
    }
}
