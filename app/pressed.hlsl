// The screen that sinks in where it is pressed
cbuffer C : register(b0) { float2 mouse, size; float press, dent, radius, unused; float2 shift, unused2; };
Texture2D screen : register(t0); SamplerState linearClamp : register(s0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
float4 ps(float4 at : SV_Position) : SV_Target {
    float2 pos = at.xy + shift;
    float2 d = pos - mouse;
    float g = exp(-dot(d, d) / (2 * radius * radius));
    g = max(0, g - .02) / .98;
    // the edges of the screen hold on to the picture
    float2 hold = smoothstep(0, radius * .7, min(pos, size - pos));
    float2 src = pos + d * hold * (press * dent * g);
    return float4(screen.SampleLevel(linearClamp, src / size, 0).rgb, 1);
}
