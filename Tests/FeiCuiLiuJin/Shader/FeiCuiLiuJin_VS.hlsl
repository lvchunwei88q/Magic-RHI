// FeiCuiLiuJin - vertex shader: a full-screen triangle, passing position and uv straight through.

struct VSInput
{
    float4 Position : POSITION;
    float2 UV       : TEXCOORD0;
};

struct VSOutput
{
    float4 Position : SV_POSITION;
    float2 UV       : TEXCOORD0;
};

VSOutput main(VSInput Input)
{
    VSOutput Output;
    Output.Position = Input.Position;
    Output.UV       = Input.UV;
    return Output;
}
