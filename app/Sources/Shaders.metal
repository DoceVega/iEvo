#include <metal_stdlib>
using namespace metal;

struct Capsule { float2 a; float2 b; float radius; float pad; float4 color; };
struct Vertex { float2 position; float2 pad; float4 color; };
struct View { float2 camera; float2 scale; };   // scale = clip units per metre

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
    float shade = 1.0 + 0.25 * clamp(-d / max(in.radius, 1e-4), 0.0, 1.0);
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
