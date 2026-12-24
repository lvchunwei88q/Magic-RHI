struct PSInput
{
    float4 pos : SV_POSITION;
    float4 Color : TEXCOORD1;
};

float4 main(PSInput input) : SV_Target
{
    return float4(input.Color.rgb, 1.0f);
}