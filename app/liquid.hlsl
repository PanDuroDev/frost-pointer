// The liquid glass: first the field of distances, then the glass itself
struct Drop { float4 a, b, tint, box; };
cbuffer C : register(b0) { float2 size; float scale, melt; float count, fade, gap, mist; float4 knob, turn; Drop drops[40]; };
Texture2D behind : register(t0); Texture2D ink : register(t1); Texture2D field : register(t2); Texture2D tints : register(t3);
SamplerState smp : register(s0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }

float piece(float2 p, Drop o) {
    float s, c;
    sincos(o.a.x, s, c);
    float2 dir = float2(s, -c);
    float ball = length(p - dir * o.a.y) - o.a.z;
    if (o.a.w <= 0) return ball;
    float across = p.x * c + p.y * s;
    float2 q = float2(sqrt(across * across + 36), dot(p, dir));  // rounded in the middle, where the two sides meet
    float sh, ch;
    sincos(o.b.y, sh, ch);
    float2 e = float2(ch * q.x - sh * q.y + gap + o.b.z, sh * q.x + ch * q.y);
    float th = o.b.x - o.b.z;
    // distance to the band and to its sides, joined so that it has no jumps anywhere
    float2 away = float2(abs(length(q) - o.a.y) - th, e.x);
    float ring = min(max(away.x, away.y), 0) + length(max(away, 0)) - o.b.z;
    return lerp(ball, ring, o.a.w);
}

struct Field { float4 d : SV_Target0; float4 tint : SV_Target1; };
Field mix(float4 pos : SV_Position) {
    float2 p = (pos.xy - size * .5) / scale;
    float sum = 1e-12, soft = 0;
    float4 tint = 0;
    for (int i = 0; i < (int)count; i++) {
        Drop o = drops[i];
        float d;
        if (o.box.z > 0) {
            float2 q = abs(p - o.box.xy) - o.box.zw + o.b.z;
            d = length(max(q, 0)) + min(max(q.x, q.y), 0) - o.b.z;
        } else d = piece(p, o);
        float w = exp(-max(d, -90) / melt);
        sum += w, soft += w * o.b.w, tint += w * o.tint;
    }
    Field f;
    f.d = float4(-melt * log(sum), soft / sum, 0, 0);
    f.tint = tint / sum;
    return f;
}

static const float2 kTaps[12] = { {-.33,-.40}, {.96,-.19}, {-.84,.07}, {.18,-.93}, {.44,.36}, {-.20,.62}, {.52,.77}, {-.69,-.66}, {.19,-.29}, {-.55,.83}, {.79,-.57}, {-.10,.11} };

float3 through(float2 at, float blur) {
    float3 c = 0;
    float lod = log2(max(blur * .55, 1));
    for (int i = 0; i < 12; i++) c += behind.SampleLevel(smp, (at + kTaps[i] * blur) / size, lod).rgb;
    return c / 12;
}

float4 shade(float2 pos) {
    float2 uv = pos.xy / size, px = 1 / size;
    float4 f = field.SampleLevel(smp, uv, 0);
    float d = f.x, soft = max(f.y, .7);
    float2 n = float2(field.SampleLevel(smp, uv + float2(px.x, 0), 0).x - field.SampleLevel(smp, uv - float2(px.x, 0), 0).x,
                      field.SampleLevel(smp, uv + float2(0, px.y), 0).x - field.SampleLevel(smp, uv - float2(0, px.y), 0).x);
    n /= max(length(n), .0001);
    float in_ = smoothstep(soft, -soft, d), deep = max(-d, 0);
    float above = field.SampleLevel(smp, uv - float2(0, 5 * scale) * px, 0).x;
    float shadow = .30 * exp(-max(above, 0) / 7) * (1 - in_);
    // a little of the mist hangs around what moves fast
    float fog = mist * .26 * exp(-max(d, 0) / 11) * (1 - in_);

    // what lies around the glass has run out before the window ends
    float2 rest = min(pos.xy, size - pos.xy) / scale;
    float room = smoothstep(2, 34, min(rest.x, rest.y));
    shadow *= room, fog *= room;

    // most of the picture is no glass: nothing has to be looked up there
    float3 c = 0;
    [branch] if (in_ > 0) {
    float edge = pow(1 - saturate(deep / 15), 2.2);
    float4 tint = tints.SampleLevel(smp, uv, 0);
    float clear = saturate(-tint.a);                  // a pane to look through
    float2 at = pos.xy + n * edge * lerp(20, 7, clear) * scale;       // light from further out is bent in at the rim
    c = through(at, (lerp(9, 2.5, edge) * scale + soft) * (1 - clear));
    float grey = dot(c, float3(.299, .587, .114));
    c = lerp(grey.xxx, c, 1.35 - .35 * clear);
    c = lerp(c, tint.rgb, max(tint.a, 0) * (1 - .30 * edge));
    c += .05 * saturate(1 - (pos.y / size.y)) * (1 - clear);
    float light = dot(n, normalize(float2(-.55, -.84)));
    float rim = exp(-pow((deep - 1.1) / 1.0, 2)), glow = exp(-deep / 5);
    c += rim * (.20 + .75 * pow(saturate(light), 1.5) + .42 * pow(saturate(-light), 2.5));
    c += glow * .13 * pow(saturate(light), 2);
    }

    float4 mark = 0;
    if (soft < 1.3) mark = ink.SampleLevel(smp, uv, 0);
    else {
        for (int i = 0; i < 12; i++) mark += ink.SampleLevel(smp, uv + kTaps[i] * soft * .8 * scale * px, 0);
        mark /= 12;
    }
    float4 o = float4(saturate(c) * in_, in_);
    o = o * (1 - fog) + float4(.9, .93, 1, 1) * fog;
    o.a = max(o.a, 0);
    o += float4(0, 0, 0, shadow) * (1 - o.a);
    return mark + o * (1 - mark.a);
}

// The knob of a bar lies on top of all this: white while it rests, clear glass that enlarges what is below it while it moves
float4 glass(float4 pos : SV_Position) : SV_Target {
    float4 o = shade(pos.xy);
    if (knob.w > 0) {
        float2 p = (pos.xy - size * .5) / scale - knob.xy, q = float2(dot(p, turn.xy), dot(p, float2(-turn.y, turn.x)));
        float2 core = float2(q.x - clamp(q.x, -(knob.z - knob.w), knob.z - knob.w), q.y);
        float far = length(core), d = far - knob.w, clear = saturate(turn.z), in_ = smoothstep(.7, -.7, d);
        float2 n = core / max(far, .001);
        n = n.x * turn.xy + n.y * float2(-turn.y, turn.x);
        float dark = exp(-max(length(float2(core.x, core.y)) - knob.w - 1, 0) / 4.5) * .34 * (1 - in_);
        o = o * (1 - dark) + float4(0, 0, 0, dark);
        if (in_ > 0) {
            float deep = max(-d, 0), bend = pow(1 - saturate(deep / (knob.w * .75)), 2);
            float2 at = (knob.xy + p * .74 - n * bend * knob.w * .55) * scale + size * .5;
            float4 below = shade(at);
            float3 c = below.rgb + behind.SampleLevel(smp, at / size, 0).rgb * (1 - below.a);
            c = c * .94 + .07;
            float light = dot(n, normalize(float2(-.55, -.84)));
            c += exp(-pow((deep - .9) / .9, 2)) * (.34 + .62 * pow(saturate(light), 1.4) + .48 * pow(saturate(-light), 2));
            c += exp(-deep / 4) * .16 * saturate(-light);
            float3 solid = 1 - .07 * smoothstep(0, 1, saturate(.5 - light * .5)) * exp(-deep / 5);
            c = lerp(solid, saturate(c), clear);
            o = o * (1 - in_) + float4(c, 1) * in_;
        }
    }
    return o * fade;
}
