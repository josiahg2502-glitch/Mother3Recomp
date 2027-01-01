// The finished window picture, in light instead of sRGB steps. 1.0 is 80 nits.
Texture2D<float4> picture : register(t0);
cbuffer Screen : register(b0) { float white; float peak; float2 unused; };

float4 vs(uint id : SV_VertexID) : SV_Position {
    return float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1);
}

float4 ps(float4 at : SV_Position) : SV_Target {
    float4 c = picture.Load(int3(at.xy, 0));
    float3 light = c.rgb <= 0.04045 ? c.rgb / 12.92 : pow((c.rgb + 0.055) / 1.055, 2.4);
    // Alpha 1 is an ordinary pixel; towards one half it gives off light.
    float more = c.a < 0.5 ? 0 : saturate((1 - c.a) * 2);
    return float4(light * white * (1 + more * (peak - 1)), 1);
}
