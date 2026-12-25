#include <metal_stdlib>
using namespace metal;

struct Capsule { float2 a; float2 b; float radius; float pad; float4 color; };
struct Vertex { float2 position; float2 pad; float4 color; };
struct View { float2 camera; float2 scale; };   // scale = clip units per metre

static float hash21(float2 p) {
    p = fract(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
static float noise2(float2 p) {
    float2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + float2(1, 0)), f.x),
               mix(hash21(i + float2(0, 1)), hash21(i + float2(1, 1)), f.x), f.y);
}

// ---- Simple rounded shapes ---------------------------------------------------

struct CapsuleOut {
    float4 position [[position]];
    float2 world;
    float2 a [[flat]];
    float2 b [[flat]];
    float radius [[flat]];
    float4 color [[flat]];
};

vertex CapsuleOut capsule_vertex(uint v [[vertex_id]], uint i [[instance_id]],
                                 const device Capsule *items [[buffer(0)]], constant View &view [[buffer(1)]]) {
    Capsule c = items[i];
    float2 d = c.b - c.a;
    float len = length(d);
    float2 x = len > 1e-5 ? d / len : float2(1, 0);
    float2 y = float2(-x.y, x.x);
    float pad = c.radius * 1.25 + 0.01;
    float2 corner = float2((v == 1 || v == 3) ? 1 : 0, (v >= 2) ? 1 : 0);
    float2 p = c.a + x * mix(-pad, len + pad, corner.x) + y * mix(-pad, pad, corner.y);
    CapsuleOut o;
    o.position = float4((p - view.camera) * view.scale, 0, 1);
    o.world = p;
    o.a = c.a; o.b = c.b; o.radius = c.radius; o.color = c.color;
    return o;
}

fragment float4 capsule_fragment(CapsuleOut in [[stage_in]]) {
    float2 pa = in.world - in.a, ba = in.b - in.a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-8), 0.0, 1.0);
    float d = length(pa - ba * h) - in.radius;
    float edge = max(fwidth(d), 1e-5);
    float alpha = 1.0 - smoothstep(-edge, edge, d);
    if (alpha <= 0.001) discard_fragment();
    float shade = 1.0 + 0.18 * clamp(-d / max(in.radius, 1e-4), 0.0, 1.0);
    return float4(in.color.rgb * shade, in.color.a * alpha);
}

struct FlatOut { float4 position [[position]]; float4 color; };

vertex FlatOut flat_vertex(uint v [[vertex_id]], const device Vertex *vertices [[buffer(0)]],
                           constant View &view [[buffer(1)]]) {
    FlatOut o;
    o.position = float4((vertices[v].position - view.camera) * view.scale, 0, 1);
    o.color = vertices[v].color;
    return o;
}

fragment float4 flat_fragment(FlatOut in [[stage_in]]) { return in.color; }

// ---- Skin: one smooth body per creature --------------------------------------

struct SkinSegment { float2 a; float2 b; float ra; float rb; float armor; float coat; };
struct SkinBody {
    float2 lo; float2 hi;
    float4 color;    // rgb pigment, a = pattern amount
    float4 accent;   // rgb belly and markings, a = selected
    uint first; uint count; float seed; float light;
};

struct SkinOut {
    float4 position [[position]];
    float2 world;
    uint body [[flat]];
};

vertex SkinOut skin_vertex(uint v [[vertex_id]], uint i [[instance_id]],
                           const device SkinBody *bodies [[buffer(0)]], constant View &view [[buffer(1)]]) {
    SkinBody b = bodies[i];
    float2 p = float2((v == 1 || v == 3) ? b.hi.x : b.lo.x, (v >= 2) ? b.hi.y : b.lo.y);
    SkinOut o;
    o.position = float4((p - view.camera) * view.scale, 0, 1);
    o.world = p;
    o.body = i;
    return o;
}

// Distance to a capsule whose two ends have different radii (after I. Quilez).
static float taper(float2 p, float2 a, float2 b, float ra, float rb) {
    float2 ba = b - a;
    float l2 = dot(ba, ba);
    float rr = ra - rb;
    if (l2 <= rr * rr + 1e-8) return min(length(p - a) - ra, length(p - b) - rb);
    float a2 = l2 - rr * rr;
    float il2 = 1.0 / l2;
    float2 pa = p - a;
    float y = dot(pa, ba);
    float z = y - l2;
    float2 q = pa * l2 - ba * y;
    float x2 = dot(q, q);
    float y2 = y * y * l2;
    float z2 = z * z * l2;
    float k = sign(rr) * rr * rr * x2;
    if (sign(z) * a2 * z2 > k) return sqrt(x2 + z2) * il2 - rb;
    if (sign(y) * a2 * y2 < k) return sqrt(x2 + y2) * il2 - ra;
    return (sqrt(x2 * a2 * il2) + y * rr) * il2 - ra;
}

fragment float4 skin_fragment(SkinOut in [[stage_in]], const device SkinBody *bodies [[buffer(0)]],
                              const device SkinSegment *segments [[buffer(1)]]) {
    SkinBody body = bodies[in.body];
    float d = 1e6, nearest = 1e6, along = 0, across = 0, radius = 0.05, armor = 0, coat = 0, index = 0;
    for (uint i = 0; i < body.count; i++) {
        SkinSegment s = segments[body.first + i];
        float e = taper(in.world, s.a, s.b, s.ra, s.rb);
        // Smooth union: neighbouring parts melt into one another.
        float k = max(min(s.ra, s.rb) * 0.9, 0.004);
        float h = clamp(0.5 + 0.5 * (d - e) / k, 0.0, 1.0);
        d = mix(d, e, h) - k * h * (1.0 - h);
        if (e < nearest) {
            nearest = e;
            float2 ba = s.b - s.a;
            float len = max(length(ba), 1e-5);
            float2 x = ba / len, y = float2(-x.y, x.x);
            if (y.y < 0) y = -y;
            along = dot(in.world - s.a, x);
            radius = mix(s.ra, s.rb, clamp(along / len, 0.0, 1.0));
            across = dot(in.world - s.a, y) / max(radius, 1e-4);
            armor = s.armor;
            coat = s.coat;
            index = float(i);
        }
    }
    float px = max(fwidth(in.world.x), 1e-5);
    // Pelt: a ragged outline, longer the better it insulates.
    if (coat > 0.05) {
        float tuft = noise2(in.world * (26.0 / max(radius * 14.0, 0.4)) + body.seed);
        d -= coat * radius * 0.55 * tuft;
    }
    float rim = max(px * 1.1, min(radius * 0.13, 0.012));
    float chosen = body.accent.a;
    float outer = rim + (chosen > 0.5 ? px * 3.0 : 0.0);
    float alpha = 1.0 - smoothstep(-px, px, d - outer);
    if (alpha <= 0.001) discard_fragment();

    float2 local = float2(along / max(radius, 1e-4) + index * 2.3, across);
    float3 colour = body.color.rgb;
    // Countershading: darker back, paler belly.
    float belly = smoothstep(0.25, -0.75, across);
    colour = mix(colour * 0.92, body.accent.rgb, belly * 0.75);
    float amount = body.color.a;
    float spots = smoothstep(0.62, 0.72, noise2(local * 1.7 + body.seed * 7.0));
    float stripes = smoothstep(0.55, 0.85, sin(local.x * 3.6 + noise2(local + body.seed) * 2.5));
    float mark = fract(body.seed * 3.7) < 0.5 ? spots : stripes;
    colour = mix(colour, body.accent.rgb * 0.45, mark * amount * (1.0 - belly));
    // Armour: overlapping plates along the back.
    if (armor > 0.04) {
        float cover = smoothstep(0.75 - armor * 1.6, 0.95 - armor * 1.6, across);
        float scale = fract(local.x * 1.15 - across * 0.25);
        float3 plate = mix(float3(0.55, 0.50, 0.42), body.color.rgb, 0.35) * (0.65 + 0.55 * scale);
        colour = mix(colour, plate, cover * clamp(armor * 2.0, 0.0, 1.0));
    }
    colour *= 0.95 + 0.1 * noise2(in.world * 90.0);
    // Rounded shading from the slope of the distance field.
    float2 grad = float2(dfdx(d), -dfdy(d));
    float2 n = grad / max(length(grad), 1e-6);
    float depth = clamp(-d / max(radius, 1e-4), 0.0, 1.0);
    float tilt = 1.0 - depth;
    float lit = dot(n, normalize(float2(-0.35, 0.94))) * tilt;
    colour *= 0.82 + 0.38 * lit + 0.18 * depth;
    colour += pow(max(lit, 0.0), 4.0) * 0.22;
    colour *= body.light;
    float3 edge = chosen > 0.5 && d > rim ? float3(1.0) : body.color.rgb * 0.18;
    colour = mix(colour, edge, smoothstep(-rim - px, -rim + px, d));
    return float4(colour, alpha);
}

// ---- Sky and distant land ----------------------------------------------------

struct Sky {
    float2 camera; float2 size;   // size = visible half extents in metres
    float daylight; float phase; float time; float overcast;
    float4 land;                  // colour of the distant hills here
};
struct SkyOut { float4 position [[position]]; float2 uv; };

vertex SkyOut sky_vertex(uint v [[vertex_id]]) {
    float2 p = float2((v == 1 || v == 3) ? 1 : -1, (v >= 2) ? 1 : -1);
    SkyOut o;
    o.position = float4(p, 0, 1);
    o.uv = p;
    return o;
}

fragment float4 sky_fragment(SkyOut in [[stage_in]], constant Sky &s [[buffer(0)]]) {
    float light = s.daylight;
    float t = clamp(in.uv.y * 0.5 + 0.5, 0.0, 1.0);
    float3 nightLow = float3(0.07, 0.09, 0.18), nightHigh = float3(0.01, 0.02, 0.06);
    float3 dayLow = float3(0.72, 0.86, 0.93), dayHigh = float3(0.27, 0.53, 0.82);
    float k = smoothstep(0.12, 0.95, light);
    float3 c = mix(mix(nightLow, nightHigh, t), mix(dayLow, dayHigh, t), k);
    float dusk = clamp(1.0 - abs(light - 0.45) * 3.2, 0.0, 1.0);
    c = mix(c, float3(0.95, 0.52, 0.32), dusk * (1.0 - t) * 0.75);
    float aspect = s.size.x / max(s.size.y, 0.001);
    float2 q = float2(in.uv.x * aspect, in.uv.y);
    // Sun by day, moon by night.
    float a = s.phase * 6.2831853;
    float2 sun = float2(-cos(a) * aspect * 0.8, sin(a) * 0.75);
    float sd = length(q - sun);
    c += float3(1.0, 0.92, 0.65) * (smoothstep(0.065, 0.055, sd) + 0.22 * exp(-sd * 6.0)) * step(0.0, sin(a));
    float md = length(q + sun * float2(1, 1));
    c += float3(0.82, 0.86, 1.0) * smoothstep(0.045, 0.038, md) * (1.0 - k) * step(sin(a), 0.0);
    float2 cell = floor(q * 38.0);
    float star = step(0.985, hash21(cell)) * smoothstep(0.25, 0.05, length(fract(q * 38.0) - 0.5));
    c += star * (1.0 - k) * t;
    float cloud = noise2(float2(q.x * 1.6 + s.camera.x * 0.02 + s.time * 0.006, q.y * 4.5));
    cloud = smoothstep(0.58 - s.overcast * 0.35, 0.95, cloud) * smoothstep(-0.1, 0.5, in.uv.y);
    c = mix(c, float3(0.93, 0.95, 0.97) * (0.25 + 0.75 * k), cloud * (0.55 + 0.4 * s.overcast));
    c = mix(c, float3(0.35, 0.38, 0.42) * (0.3 + 0.7 * k), s.overcast * 0.35);
    // Two ranges of distant hills that move more slowly than the foreground.
    float world = in.uv.x * s.size.x, y = s.camera.y + in.uv.y * s.size.y;
    for (int layer = 0; layer < 2; layer++) {
        float par = layer == 0 ? 0.18 : 0.42;
        float x = s.camera.x * par + world * 0.6;
        float ridge = (layer == 0 ? 4.6 : 2.2) + 2.6 * noise2(float2(x * 0.11 + float(layer) * 9.0, 0.5))
                      + 0.8 * noise2(float2(x * 0.45, 3.5));
        ridge += s.camera.y * (1.0 - par) * 0.5;
        float m = smoothstep(ridge + 0.05, ridge - 0.05, y);
        float3 hill = s.land.rgb * (layer == 0 ? 0.75 : 0.55);
        hill = mix(hill, c, layer == 0 ? 0.55 : 0.3);
        c = mix(c, hill * (0.45 + 0.55 * k), m);
    }
    return float4(c, 1);
}
