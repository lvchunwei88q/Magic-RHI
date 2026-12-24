struct VSInput
{
    float4 position : POSITION;
    float4 color : COLOR;
};

struct VSOutput
{
    float4 pos : SV_POSITION;
    float4 Color : TEXCOORD1;
};

VSOutput main(VSInput input)
{
    VSOutput result;
    result.pos = input.position;
    result.Color = input.color;
    return result;
}