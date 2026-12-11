// FeiCuiLiuJin - a fluid painting (HLSL port of the GLSL original; procedural noise only, no textures).
//
// Only the default mode of the original survives: IQ's two-level nested domain warp, the jade / gold-leaf layering and the fine gold veins.
// The nebula mode, the three-column tutorial view and the stage 0/1 branches are gone; add them back from the comments if you need them.

// Four 32-bit constants in b0: resolution (2) + time (1) + padding (1).
// D3D12 uses root constants and fills the b0 slots directly. The Vulkan backend maps root constants
// onto push constants, so the block must be marked vk::push_constant or the compiler treats it as a UBO descriptor.
// The two spellings differ, so the FEI_PUSH_CONSTANT macro switches between them from the C++ side.
// The fields are deliberately not named Resolution/Time so the macros below cannot replace themselves.
struct FrameParams
{
    float2 Res;       // pixel size
    float  TimeValue; // seconds
    float  Unused;
};

#if defined(FEI_PUSH_CONSTANT)
[[vk::push_constant]] ConstantBuffer<FrameParams> g_Frame : register(b0);
#define Resolution (g_Frame.Res)
#define Time       (g_Frame.TimeValue)
#else
cbuffer FrameParamsCB : register(b0)
{
    float2 Res;
    float  TimeValue;
    float  Unused;
};
#define Resolution (Res)
#define Time       (TimeValue)
#endif

struct PSInput
{
    float4 Position : SV_POSITION;
    float2 UV       : TEXCOORD0;
};

// The original u_params / u_view, baked to defaults here; bring them back if you want to tweak them.
static const float  WarpAmt = 1.0;   // u_params.x
static const float  GoldAmt = 1.0;   // u_params.y
static const float  Spd     = 1.0;   // u_params.z
static const float2 View    = float2(0.5, 0.5); // u_view

// 3-4-5 rotation applied before every fBM octave, to kill the axis-aligned grid pattern.
static const float2x2 FbmRot = float2x2(0.8, -0.6, 0.6, 0.8);

float hash21(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

// C2-continuous quintic value noise: the derivative vanishes on cell borders, so fluid-like ridges show no seams.
float qnoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float a = hash21(i);
    float b = hash21(i + float2(1.0, 0.0));
    float c = hash21(i + float2(0.0, 1.0));
    float d = hash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float fbm4(float2 p)
{
    float f = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i)
    {
        f += a * qnoise(p);
        p = mul(FbmRot, p) * 2.02 + float2(11.3, 7.1);
        a *= 0.5;
    }
    return f / 0.9375;
}

float fbm6(float2 p)
{
    float f = 0.0;
    float a = 0.5;
    for (int i = 0; i < 6; ++i)
    {
        f += a * qnoise(p);
        p = mul(FbmRot, p) * 2.03 + float2(13.7, 9.2);
        a *= 0.5;
    }
    return f / 0.984375;
}

// Corner falloff plus dithering against banding (the original used gl_FragCoord; this uses SV_POSITION pixel coords).
float3 finishColor(float3 c, float2 p, float2 pixel)
{
    c = max(c, 0.0);
    c *= 1.0 - 0.06 * smoothstep(0.5, 2.3, length(p));
    c += (hash21(pixel) - 0.5) / 255.0;
    return saturate(c);
}

float4 main(PSInput Input) : SV_Target
{
    const float2 uv = Input.UV;
    const float aspect = Resolution.x / Resolution.y;
    const float2 p = (uv * 2.0 - 1.0) * float2(aspect, 1.0);

    const float t = Time * Spd * 0.22;
    const float2 drag = float2((View.x - 0.35) * 0.55, (View.y - 0.12) * 0.55);
    const float3 lightDir = normalize(float3(-0.52 + drag.x * 0.65, 0.62 + drag.y * 0.55, 0.78));
    const float2 sp = p * 1.48 + drag * 0.45;

    // IQ's two-level nested domain warp: f(p + w * f(p + w * f(p))).
    const float2 q = float2(
        fbm4(sp + t * float2(0.16, 0.11)),
        fbm4(sp + float2(5.2, 1.3) - t * float2(0.13, 0.17)));
    const float2 r = float2(
        fbm4(sp + WarpAmt * 3.2 * (q - 0.5) + float2(1.7, 9.2) + t * float2(0.24, -0.14)),
        fbm4(sp + WarpAmt * 3.2 * (q - 0.5) + float2(8.3, 2.8) + t * float2(-0.18, 0.22)));
    const float2 dom = sp + WarpAmt * 3.1 * (r - 0.5);
    const float f = fbm6(dom);

    // Imperial-green jade + 24K gold leaf.
    const float3 colVoid  = float3(0.002, 0.012, 0.014);
    const float3 colDeep  = float3(0.005, 0.055, 0.052);
    const float3 colMid   = float3(0.014, 0.235, 0.185);
    const float3 colLight = float3(0.110, 0.540, 0.410);
    const float3 colCream = float3(0.760, 0.860, 0.780);
    const float3 goldBase = float3(0.950, 0.620, 0.130);
    const float3 goldSpec = float3(1.350, 1.140, 0.620);

    // Layering from the recesses up to the highlights, refined with the intermediate q / r fields.
    const float fContrast = smoothstep(0.16, 0.86, f);
    float3 col = lerp(colVoid, colDeep, smoothstep(0.08, 0.52, f));
    col = lerp(col, colMid, smoothstep(0.30, 0.76, fContrast * 0.75 + q.x * 0.45));
    const float silkMask = smoothstep(0.42, 0.84, r.x) * smoothstep(0.24, 0.78, f);
    col = lerp(col, colLight, silkMask * 0.82);
    const float creamMask = smoothstep(0.62, 0.92, r.x * 0.55 + f * 0.60) * smoothstep(0.35, 0.85, q.y);
    col = lerp(col, colCream, creamMask * 0.42);
    const float inkCrevice = 1.0 - smoothstep(0.18, 0.50, r.y);
    col = lerp(col, colVoid, inkCrevice * 0.74);

    // Height-field normal from the numerical gradient of the fbm, which gives the resin its wet sheen.
    const float eps = 0.014;
    const float fx = fbm6(dom + float2(eps, 0.0));
    const float fy = fbm6(dom + float2(0.0, eps));
    const float2 grad = float2(fx - f, fy - f) / eps;
    const float3 N = normalize(float3(-grad * 0.48, 1.0));
    const float3 V = float3(0.0, 0.0, 1.0);
    const float3 H = normalize(lightDir + V);
    const float dif  = clamp(dot(N, lightDir), 0.0, 1.0);
    const float spec = pow(clamp(dot(N, H), 0.0, 1.0), 56.0);
    const float rimSpec = pow(clamp(dot(N, normalize(float3(-lightDir.x, -lightDir.y, 0.9) + V)), 0.0, 1.0), 22.0);
    const float ao = 0.42 + 0.58 * smoothstep(0.12, 0.74, f);
    col *= (0.34 + 0.96 * dif) * ao;
    col += lerp(colCream, float3(1.0, 1.0, 1.0), 0.6) * spec * 0.36;
    col += colLight * rimSpec * 0.10;

    // Gold veins: sharp lines pulled out along the iso-contours of the intermediate warp field.
    const float contourA = abs(frac(r.y * 2.15 + f * 1.35 + 0.12) - 0.5);
    const float contourB = abs(frac(r.x * 1.65 - q.y * 1.20 + 0.35) - 0.5);
    const float widthMod = 0.65 + 0.75 * q.x;
    const float veinMain = exp(-contourA * (72.0 / widthMod)) * smoothstep(0.22, 0.68, f);
    const float veinFine = exp(-contourB * 115.0) * smoothstep(0.45, 0.82, r.x) * 0.58;
    const float goldMask = clamp((veinMain + veinFine) * GoldAmt, 0.0, 1.0);
    const float flake = 0.72 + 0.56 * qnoise(dom * 36.0);
    const float goldLit = 0.38 + 1.15 * dif + 1.45 * pow(clamp(dot(N, H), 0.0, 1.0), 24.0);
    const float3 goldCol = goldBase * goldLit * flake + goldSpec * spec * 1.35;
    const float goldShadow = exp(-abs(contourA - 0.022) * 85.0) * smoothstep(0.24, 0.70, f) * GoldAmt;
    col *= (1.0 - 0.42 * goldShadow);
    col = lerp(col, goldCol, clamp(goldMask * 0.92, 0.0, 0.96));
    col += goldSpec * pow(veinMain, 3.0) * GoldAmt * (0.20 + 0.55 * spec);

    // Approximate ACES tone curve + sRGB.
    //col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
    //col = pow(saturate(col), (1.0 / 2.2).xxx);

    return float4(finishColor(col, p, Input.Position.xy), 1.0);
}



