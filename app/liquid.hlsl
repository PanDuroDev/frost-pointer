// The liquid glass: first the field of distances, then what lies behind it as frost shows it, then the glass itself.
// How the glass looks - frost, tone, bend, rim, mirror, hairline, shadow and the light of a press - is that of
// Liquid Glass UI (github.com/bilalgursen/liquid-glass) and of Liquid Glass (github.com/unzoid/liquid-glass), both MIT,
// with their numbers as they stand: see THIRD-PARTY.md. Lengths are in units of 1/96 inch, as on a web page
struct Drop { float4 a, b, tint, box; };
cbuffer C : register(b0) { float2 size; float scale, melt; float count, fade, gap, mist; float4 knob, turn;
    float4 aim;    // where the pointer is, how much it counts, and the tone of the glass: 0 dark, 1 light
    float4 press;  // where it was pressed, how white that makes it, and how far that reaches
    float4 held;   // the middle of what was pressed, how much its light lifts the glass, and how far that reaches
    float4 made;   // how much it is drawn to white or black over text, how much of the material there is (-.5 to .5), the shadow's share, 1: floats
    Drop drops[64]; };
Texture2D behind : register(t0); Texture2D ink : register(t1); Texture2D field : register(t2); Texture2D tints : register(t3); Texture2D place : register(t4); Texture2D frost : register(t5);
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

// Corners that ease into the edges
float2 turned(float s, float psi) {
    float from = 1.5707963 - .7853982 * s;
    if (s < 1e-3 || psi <= from) return float2(1, 0);
    float span = 1.5707963 + atan(s) - from, root = sqrt(1 + s * s), m1 = s * root * span;
    float k1 = s * s * (-.76417 + s * (.00658 + s * (1.63745 - .77474 * s))), k2 = s * s * (.29963 + s * (-.15395 + s * (.60184 + .57503 * s)));
    float u = saturate((psi - from) / span), v = 1 - u, bump = u * u * v * v, bumps = 2 * u * v * v - 2 * u * u * v;
    float at = 1 + u * u * ((3 - 2 * u) * (root - 1) + (u - 1) * m1) + k1 * bump + k2 * bump * u;
    return float2(at, (u * (6 * v * (root - 1) + (3 * u - 2) * m1) + k1 * bumps + k2 * (bumps * u + bump)) / span);
}
float squircle(float2 p, float2 b, float r) {
    r = min(r, min(b.x, b.y));
    float2 q = abs(p) - b + r;
    float edge = max(q.x, q.y) - r, span = length(q);
    if (r < 1e-3) return edge;
    float2 s = clamp(b / r - 1, 0, .8125);
    // outside the rounding of a pill the plain distance is the right one
    float plain = length(max(q, 0)) + min(max(q.x, q.y), 0) - r;
    if (span < 1e-4 || q.y < -s.y * q.x || q.x < -s.x * q.y) return plain;
    float phi = atan2(q.y, q.x);
    bool top = phi > .7853982;
    float2 t = turned(top ? s.x : s.y, top ? phi : 1.5707963 - phi);
    float slope = t.y / t.x;
    return max((span - r * t.x) / sqrt(1 + slope * slope), edge);
}

struct Field { float4 d : SV_Target0; float4 tint : SV_Target1; float4 place : SV_Target2; };
Field mix(float4 pos : SV_Position) {
    float2 p = (pos.xy - size * .5) / scale;
    float sum = 1e-12, soft = 0;
    float4 tint = 0, where = 0;
    for (int i = 0; i < (int)count; i++) {
        Drop o = drops[i];
        float d;
        float4 here;
        if (o.box.z > 0) {
            d = squircle(p - o.box.xy, o.box.zw, o.b.z);
            here = o.box;
        } else {
            d = piece(p, o);
            float s, c;
            sincos(o.a.x, s, c);
            float thick = lerp(o.a.z, o.b.x, saturate(o.a.w));
            here = float4(o.a.y * float2(s, -c), max(thick, lerp(o.a.z, o.b.y * o.a.y, saturate(o.a.w))), thick);
        }
        float w = exp(-max(d, -90) / melt);
        sum += w, soft += w * o.b.w, tint += w * o.tint, where += w * here;
    }
    Field f;
    f.d = float4(-melt * log(sum), soft / sum, 0, 0);
    f.tint = tint / sum;
    f.place = where / sum;
    return f;
}

static const float2 kTaps[12] = { {-.33,-.40}, {.96,-.19}, {-.84,.07}, {.18,-.93}, {.44,.36}, {-.20,.62}, {.52,.77}, {-.69,-.66}, {.19,-.29}, {-.55,.83}, {.79,-.57}, {-.10,.11} };

// What lies behind, as it is seen through frost: a wide soft blur, its colours weighed by how light the glass is. A quarter
// of the size is enough for it, and it is only made once for every picture of the screen
float4 frosting(float4 pos : SV_Position) : SV_Target {
    float2 at = pos.xy * 4;
    float sigma = 10 * (1 + .8 * made.y) * scale, weigh = lerp(.8, 1.4, aim.w), lod = max(log2(sigma * .8) - .5, 0), total = 0;
    float3 sum = 0;
    for (int i = 0; i < 32; i++) {
        float f = i + .5, r = sqrt(f / 32) * 2.5 * sigma, a = f * 2.39996323, w = exp(-.5 * r * r / (sigma * sigma));
        sum += pow(max(behind.SampleLevel(smp, (at + r * float2(cos(a), sin(a))) / size, lod).rgb, 1e-5), weigh) * w;
        total += w;
    }
    return float4(pow(sum / total, 1 / weigh), 1);
}

float luma(float3 c) { return dot(c, float3(.2126, .7152, .0722)); }
float3 frosted(float2 at) {
    float2 n;
    frost.GetDimensions(n.x, n.y);
    return frost.SampleLevel(smp, at / (4 * n), 0).rgb;
}
float3 around(float2 at, float spread) { return behind.SampleLevel(smp, at / size, log2(max(spread * scale, 1))).rgb; }
float bevel(float within, float band) { float t = saturate(within / max(band, 1e-4)); return 1 - sqrt(t * (2 - t)); }
float cover(float d, float px) { return 1 - smoothstep(-.8 * px, .8 * px, d); }
// A thin line that fades out from the edge towards positive d
float hair(float d, float width, float px) {
    return max((7 * (cover(d - width * .173, px) + cover(d - width * .827, px)) + 16 * cover(d - width * .5, px)) / 30 - cover(d, px), 0);
}
float gauss(float x) {
    float a = abs(x) * .70710678, t = 1 + a * (.278393 + a * (.230389 + a * (.000972 + a * .078108))), t2 = t * t;
    return .5 * (1 + sign(x) * (1 - 1 / (t2 * t2)));
}
float3 dimmed(float3 k) { return pow(saturate(k), 1 / 2.2); }

// The light on light glass: a faint shade inside the lit edge and along the flanks, a sheen and a thin line on the rim. It
// comes from the side the pointer is on, and what is colourful around the glass spills onto its rim
float3 lightRim(float3 c, float2 pos, float2 n, float2 from, float within, float halfMin, float px, float2 off) {
    float facing = dot(n, from), flank = 1 - abs(facing), bump = within < 7 ? smoothstep(0, 7, within) : 1 - smoothstep(7, 18, within);
    if (within < 18) {
        c *= 1 - .019 * (max(facing, 0) * bump + flank * (1 - smoothstep(5, 17, within)));
        float shine = abs(facing * facing * facing) * lerp(1, facing > 0 ? 2.8 : .6, aim.z);
        c += (1 - c) * .099 * shine * max(1 - within / 6, 0);
        c = min(c + .297 * shine * hair(within, 1.02, px) / max(cover(-within, px), 1e-4), 1);
    }
    float reach = min(12, .6 * halfMin);
    if (within < reach) {
        float wash = 1 - within / reach;
        float2 edge = pos + n * within * scale, ray = n * 60 * scale;
        float3 last = around(edge + ray, 16), near_ = max(.42 * around(edge + ray * .33, 16) + .34 * around(edge + ray * .66, 16) + .24 * last, .62 * last);
        float hue = max(max(near_.r, near_.g), near_.b) - min(min(near_.r, near_.g), near_.b);
        float3 more = max(near_ - around(edge, 16), 0);
        float peak = max(max(more.r, more.g), more.b), line_ = hair(within, 1.2, px) / max(cover(-within, px), 1e-4);
        float glint = 1 - smoothstep(0, .75, abs(dot(off, float2(-n.y, n.x))));
        c += (1 - c) * more / sqrt(.05 + peak) * smoothstep(.008, .075, hue) * (.3 * wash * wash + (.66 + .2 * glint) * line_);
    }
    return c;
}

// The light on dark glass: shaded bands inside the rim, a line of light that leans to the pointer, and a rim that mirrors what is beside it
float3 darkRim(float3 c, float2 pos, float2 n, float2 from, float within, float halfMin, float px, float2 off, float ly) {
    float unit = min(halfMin / 60, .6), deep = min(.84 * halfMin, 26), d = -within;
    float top = (1 - smoothstep(-.05, .75, off.y)) * (1 - off.x * .12) * .18 + .02;
    c *= dimmed(1 - float3(1, 1, .72) * top);
    float up = saturate(-n.y), right = saturate(n.x), left = saturate(-n.x), down = saturate(n.y);
    c *= dimmed(1 - smoothstep(deep * -.19, deep * -.024, d) * (up + left * .6 + right * .3 + down * .15) * .22);
    c *= dimmed(1 - smoothstep(deep * -.73, deep * -.13, d) * left * .2);
    float h = (d + deep * .45) / (deep * .26);
    c *= dimmed(1 - exp(-h * h) * (right * .9 + up * .5 + left * .4 + down * .3) * .15);

    float rim = max(px * 1.1, unit), line_ = 1 - smoothstep(0, rim * 1.6, abs(d + rim * 1.8)), fall = exp(-ly * ly / (900 * unit * unit));
    line_ *= lerp(.3, 1, saturate((halfMin - 12) / 16));  // on a small button the line of light would be a border
    float studio = right * right * fall * .9 + down * down * .2 + left * left * .55, facing = saturate(dot(n, from)), away = saturate(-dot(n, from)), lean = aim.z * .4;
    float reach = clamp(1.1 * halfMin, 24, 96), into = saturate(within / max(min(.58 * halfMin, reach), 1)), look = reach * (1 - into);
    float2 edge = pos + n * within * scale, across = float2(-n.y, n.x) * reach * .7 * scale;
    float3 seen = 0, under = 0;
    static const float kShare[3] = {.25, .35, .4};
    [branch] if (into < 1) {
        [unroll] for (int i = 0; i < 3; i++) {
            float ahead = look * (.4 + .3 * i);
            float2 o = edge + n * ahead * scale, b = edge - n * min(ahead, halfMin) * scale;
            seen += (around(o, reach) * .4 + around(o + across, reach) * .3 + around(o - across, reach) * .3) * kShare[i];
            under += (around(b, reach) * .4 + around(b + across, reach) * .3 + around(b - across, reach) * .3) * kShare[i];
        }
    }
    float most = max(max(seen.r, seen.g), seen.b), back = lerp(left, away, lean);
    float3 bounce = lerp(1, seen / max(most, 1e-3), smoothstep(.08, .5, most)), white = lerp(lerp(1, bounce, down * .6), bounce * .6, back * .85);
    c += white * line_ * lerp(studio, facing * facing * .9 + away * away * .55, lean) * .55;
    float3 differs = (seen - under) * 1.8;
    float much = max(max(abs(differs.r), abs(differs.g)), abs(differs.b));
    float3 hue = differs / max(much, 1e-4);
    float mirror = saturate(max(line_, (1 - into) * .7 * smoothstep(0, rim * 1.8, within))) * min(much, 1);
    c *= 1 - max(-hue, 0) * mirror * .65;
    return c + max(saturate(under + hue) - c, 0) * mirror;
}

float4 shade(float2 pos) {
    float2 uv = pos.xy / size, px = 1 / size;
    float4 f = field.SampleLevel(smp, uv, 0), at = place.SampleLevel(smp, uv, 0), tint = tints.SampleLevel(smp, uv, 0);
    float d = f.x, soft = max(f.y, .7), one = 1 / scale;
    float2 n = float2(field.SampleLevel(smp, uv + float2(px.x, 0), 0).x - field.SampleLevel(smp, uv - float2(px.x, 0), 0).x,
                      field.SampleLevel(smp, uv + float2(0, px.y), 0).x - field.SampleLevel(smp, uv - float2(0, px.y), 0).x);
    n /= max(length(n), .0001);
    float in_ = smoothstep(soft, -soft, d), within = max(-d, 0), halfMin = max(min(at.z, at.w), 1), clear = saturate(-tint.a), solid = smoothstep(.85, .95, tint.a);

    // the shadow: deeper below what floats than below what lies on other glass
    float panel = saturate((2 * halfMin - 64) / 96);
    float3 cast = lerp(lerp(float3(7, 2.2, .012), float3(8, 12, .06), panel), float3(8, 24, lerp(.18, .12, aim.w)), made.w);
    cast = lerp(cast, float3(2, 3, .2), solid * (1 - made.w));
    float above = field.SampleLevel(smp, uv - float2(0, cast.x * scale) * px, 0).x;
    float shadow = cast.z * made.z * (1 - gauss(above / cast.y));
    float fog = mist * .26 * exp(-max(d, 0) / 11) * (1 - in_);
    // what lies around the glass has run out before the window ends
    float2 rest = min(pos.xy, size - pos.xy) / scale;
    float room = smoothstep(2, 34, min(rest.x, rest.y));
    shadow *= room, fog *= room;
    // and the thin dark line around light glass
    if (d < 2.5 && d > -2 && soft < 1.3)
        shadow += (1 - shadow) * aim.w * min(hair(d, .85, one) * .38 * lerp(.3, 1, 1 - abs(n.y)) / max(luma(behind.SampleLevel(smp, uv, 0).rgb), .35), .9);

    // most of the picture is no glass: nothing has to be looked up there
    float3 c = 0;
    [branch] if (in_ > 0) {
        float2 p = (pos.xy - size * .5) / scale, off = (p - at.xy) / max(at.zw, 1);
        float band = clamp(min(20, 2 * halfMin * lerp(.25, .36, clear)), one, halfMin), bend = bevel(within, band), pull = halfMin * min(lerp(1, 1.3, clear), 60 / halfMin) * bend;
        float3 open = 0, face = 0;
        [branch] if (clear > 0) {
            // clear glass: sharp, drawn in at the rim where its colours part, and enlarged a little where it is a lens
            float2 base = size * .5 + (at.xy + (p - at.xy) / (1 + .16 * clear * tint.r)) * scale, way = n * pull * scale;
            float part_ = .22 * bend;
            [unroll] for (int i = -3; i <= 3; i++) {
                float3 w = float3(max(-i, 0) / 6., (3 - abs(i)) / 9., max(i, 0) / 6.);
                open += behind.SampleLevel(smp, (base - way * (1 + part_ * i / 3.)) / size, 0).rgb * w;
            }
            open = lerp(behind.SampleLevel(smp, (base - way) / size, 0).rgb, open, smoothstep(0, .02, part_));
        }
        [branch] if (clear < 1) {
            face = frosted(pos.xy - n * pull * scale);
            // its tone: the lights and darks behind it are drawn together around its own
            float4 dark = float4(30 / 255., .62 * (1 - .3 * made.y), .34 * (1 - .3 * made.y), 1.3), light = float4(saturate(128 / 255. * (1 + .5 * made.y)), .55 * (1 - .5 * made.y), .06 * (1 - .5 * made.y), 1.2);
            float4 tone = lerp(dark, light, aim.w) * float4(1, 1, 1, 1 - .4 * made.y);
            tone = float4(tone.x * (1 - made.x) + made.x * aim.w, tone.yzw * (1 - made.x));
            float l = luma(face), chroma = max(max(face.r, face.g), face.b) - min(min(face.r, face.g), face.b);
            face = saturate(tone.x + l * (tone.y - tone.z * l) + (face - l) * tone.w * (1 - .38 * smoothstep(.12, .72, chroma)));
            if (within < 1) {
                float3 beyond = frosted(pos.xy + n * max(16, halfMin * .5) * bevel(within, max(16, halfMin * .4)) * scale);
                face = lerp(face, beyond, .6 * (1 - within) * aim.w);
            }
            float a = max(tint.a, 0);
            face = lerp(face, saturate(tint.rgb * lerp(.75 + .5 * luma(face), 1, solid)), a);
        }
        c = lerp(face, open, clear);

        float2 from = aim.xy - at.xy;
        from = normalize(lerp(float2(0, -1), from / max(length(from), .001), aim.z * (length(from) > .5)) + float2(1e-4, 0));
        float3 lit = c;
        [branch] if (aim.w > 0) lit = lightRim(c, pos.xy, n, from, within, halfMin, one, off);
        [branch] if (aim.w < 1) lit = lerp(darkRim(c, pos.xy, n, from, within, halfMin, one, off, p.y - at.y), lit, aim.w);
        c = lerp(lit, c, solid);

        // a press lets light in where it lands, and only into the glass that was pressed
        float2 away = at.xy - held.xy;
        float mine = exp(-dot(away, away) / 400), far = length(p - press.xy);
        float l = max(luma(c), 1e-4), glow = held.z * mine * exp(-far * far / max(held.w * held.w, 1));
        c *= pow(l, 1 / (1 + glow)) / l;
        c = lerp(c, 1, min(press.z * mine * max(1 - far / max(press.w, 1), 0), 1));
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
    o += float4(0, 0, 0, saturate(shadow)) * (1 - o.a);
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
            float deep = max(-d, 0), bend = bevel(deep, min(20, .72 * knob.w));
            float2 at = (knob.xy + p / 1.16 - n * bend * knob.w * 1.3) * scale + size * .5;
            float4 below = shade(at);
            float3 c = below.rgb + behind.SampleLevel(smp, at / size, 0).rgb * (1 - below.a);
            float light = dot(n, normalize(float2(-.35, -.94))), shine = abs(light * light * light);
            c += (1 - c) * (.1 * shine * max(1 - deep / 6, 0) + .36 * shine * hair(deep, 1.02, 1 / scale));
            float3 solid = 1 - .07 * smoothstep(0, 1, saturate(.5 - light * .5)) * exp(-deep / 5);
            c = lerp(solid, saturate(c), clear);
            o = o * (1 - in_) + float4(c, 1) * in_;
        }
    }
    return o * fade;
}
