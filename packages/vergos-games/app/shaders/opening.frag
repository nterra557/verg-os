#version 440

// The opening's dark metal honeycomb. A point of light draws one hexagon, the view goes in
// through it, the cells light up in patches, and then each one bends the window behind it,
// flares at its edge and lets go. Opening.qml keeps the time.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 area;      // the size it is drawn at, in pixels
    float time;
    float clearing; // 0 while the honeycomb holds, 1 when the window is clear
    float depth;    // 0 far away, 1 inside the first hexagon
    float trace;    // how much of the first hexagon is drawn
    float front;    // how many cells from the middle are lit
    float lit;      // 1 when the honeycomb starts lit, with no hexagon to draw
    float corner;   // the window's corner radius, in pixels
};

layout(binding = 1) uniform sampler2D window;

const vec3 deep = vec3(0.72, 0.05, 0.07);
const vec3 hot = vec3(1.0, 0.80, 0.72);
const vec2 lattice = vec2(1.0, 1.7320508);
// The widest shape the light and the clearing were drawn for. Beyond it both are stretched to
// reach the sides, and the cells are not.
const float designed = 16.0 / 9.0;

float hash(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + 1.0), f.x), f.y);
}

float hexagon(vec2 p)
{
    p = abs(p);
    return max(dot(p, vec2(0.5, 0.8660254)), p.x);
}

// Where a point is within its cell, and the middle of that cell.
vec4 cellAt(vec2 u)
{
    vec2 h = lattice * 0.5, a = mod(u + h, lattice) - h, b = mod(u, lattice) - h;
    vec2 g = dot(a, a) < dot(b, b) ? a : b;
    return vec4(g, floor((u - g) / h + 0.5) * h);
}

// How lit one edge is: strong at its corners, fading along its length, and every edge different.
float edgeLight(vec2 g, vec2 id, float k)
{
    float a = atan(g.y, g.x) / 1.0471976 + 0.5, s = abs(fract(a) * 2.0 - 1.0), e = floor(a);
    float q = hash(id * 0.731 + e * 3.17 + k);
    return mix(0.05, 1.0, pow(s, 1.6)) * mix(0.25, 1.25, q * q);
}

vec3 windowAt(vec2 q, float aspect)
{
    // Kept inside the window's rounded corners, which are empty in its picture.
    vec2 middle = 0.5 * area, from = clamp(vec2(q.x / aspect, -q.y) * area, -middle, middle);
    vec2 past = max(abs(from) - middle + corner, 0.0);
    float over = length(past);
    if (over > corner - 1.0 && corner > 1.0) {
        from -= sign(from) * past * (1.0 - (corner - 1.0) / over);
    }
    return texture(window, from / area + 0.5).rgb;
}

void main()
{
    // The design counts upwards from the bottom.
    vec2 at = vec2(qt_TexCoord0.x, 1.0 - qt_TexCoord0.y) * area;
    float aspect = area.x / area.y, wide = max(1.0, aspect / designed);
    vec2 sp = (at - 0.5 * area) / area.y, p = sp;
    vec2 ls = vec2(sp.x / wide, sp.y);
    p *= 1.0 + 0.10 * dot(ls, ls);
    float ro = (1.0 - depth) * 0.22;
    p = mat2(cos(ro), -sin(ro), sin(ro), cos(ro)) * p;
    float sc = 62.0 * pow(7.2 / 62.0, depth) * mix(1.0, 0.62, clearing * clearing);
    float px = sc / area.y;
    vec2 u = p * sc;
    vec4 c = cellAt(u);
    vec2 g = c.xy, id = c.zw;
    float d = 0.5 - hexagon(g), away = length(vec2(id.x / wide, id.y)), rn = hash(id * 0.37 + 7.0);

    // One light, wandering slowly, and everything falls away from it.
    vec2 lp = vec2(cos(time * 0.55) * 0.24, sin(time * 0.8) * 0.13 + 0.10);
    float li = exp(-dot(ls - lp, ls - lp) * 3.1);
    float vg = 1.0 - smoothstep(0.12, 1.02, length(ls * vec2(0.92, 1.25)));
    float on = smoothstep(0.0, 1.6, front - away - rn * 2.6);
    float nearFront = (front - away - rn * 2.6 - 0.8) * 0.8;
    float lead = exp(-nearFront * nearFront);
    float patchy = smoothstep(0.28, 0.86, noise(id * 0.33 + vec2(time * 0.22, -time * 0.13)));
    float across = (dot(ls, normalize(vec2(1.0, -0.45))) - (fract(time * 0.42 + 0.05) * 3.4 - 1.5)) * 3.8;
    float sw = exp(-across * across);
    float power = (0.10 + 0.95 * patchy) * (0.25 + 1.25 * li) + 0.75 * sw + 1.1 * lead;
    power *= on * vg;

    // The tile: dark metal, rounded off at its rim, catching the light.
    float bev = 1.0 - smoothstep(0.015, 0.17, d);
    vec2 dir = normalize(g + 1e-4);
    vec3 n = normalize(vec3(dir * bev * 1.1 + (vec2(hash(id), hash(id + 9.0)) - 0.5) * 0.26 + g * 0.62, 1.0));
    vec3 L = normalize(vec3((lp - ls) * 1.5, 0.55));
    vec3 V = normalize(vec3(-ls * 0.7, 1.0));
    float dif = max(dot(n, L), 0.0), spc = pow(max(dot(reflect(-L, n), V), 0.0), 34.0);
    float weave = 0.5 + 0.5 * sin((g.x * 0.866 + g.y * 0.5) * 95.0);
    weave *= 1.0 - smoothstep(0.2, 0.55, px * 10.0);
    float seam = smoothstep(0.018, 0.045, d);
    vec3 col = vec3(0.006, 0.008, 0.013);
    vec3 tile = mix(vec3(0.013, 0.018, 0.027), deep * 0.20, 0.30) * (0.25 + 1.7 * dif) * (0.82 + 0.30 * weave)
        + hot * spc * 0.26 + deep * sw * 0.10;
    col += tile * seam * on * vg * (0.35 + li);

    // Its outline: a hair line with a soft fall inwards.
    float ed = edgeLight(g, id, 0.0), w = max(0.010, px * 0.9), rim = abs(d - 0.050);
    float ln = 1.0 - smoothstep(0.0, w, rim), gw = exp(-rim * 30.0) * 0.42 + exp(-rim * 9.0) * 0.16;
    col += (mix(deep * 1.5, hot, clamp(power * ed * 1.1, 0.0, 1.0)) * ln * 2.3 + deep * 2.3 * gw) * power * ed;

    // Cells far behind, and a few close to the eye and out of focus.
    vec4 c2 = cellAt(u * 1.9 + 3.7 + lp * 1.4);
    float d2 = 0.5 - hexagon(c2.xy);
    col += deep * exp(-abs(d2) * 26.0) * 0.09 * on * vg * seam * edgeLight(c2.xy, c2.zw, 2.0) * (1.0 - depth * 0.35);
    vec4 c3 = cellAt(u * 0.30 - lp * 2.2 + vec2(0.5, 0.31));
    float d3 = 0.5 - hexagon(c3.xy);
    col += deep * exp(-d3 * d3 * 420.0) * 0.34 * edgeLight(c3.xy, c3.zw, 5.0) * smoothstep(0.25, 0.95, length(sp))
        * on * smoothstep(0.6, 1.0, depth);

    // The first hexagon: a line of light with a tail that fades behind it.
    if (lit < 0.5 && trace > 0.0) {
        const float size = 9.4;
        float best = 0.0, tail = 0.0;
        for (int i = 0; i < 6; i++) {
            float fi = float(i), a0 = 1.5707963 - fi * 1.0471976, a1 = a0 - 1.0471976;
            vec2 A = size * vec2(cos(a0), sin(a0)), side = size * vec2(cos(a1), sin(a1)) - A;
            float al = clamp(dot(u - A, side) / dot(side, side), 0.0, 1.0), pos = (fi + al) / 6.0;
            float x = length(u - A - side * al) / sc * 720.0, age = trace - pos;
            float shown = step(0.0, age) * mix(0.16 + 0.84 * exp(-max(age, 0.0) * 4.2),
                0.30 + 0.70 * pow(abs(al * 2.0 - 1.0), 1.5), smoothstep(1.0, 1.5, trace));
            float l = ((1.0 - smoothstep(0.2, 1.7, x)) * 1.3 + exp(-x * 0.16) * 0.34 + exp(-x * 0.035) * 0.10) * shown;
            best = max(best, l);
            float head = length(u - (A + side * clamp(trace * 6.0 - fi, 0.0, 1.0))) / sc * 720.0;
            if (trace < 1.0 && trace * 6.0 >= fi && trace * 6.0 < fi + 1.0) {
                tail += exp(-head * 0.20) * 1.1 + exp(-head * 0.045) * 0.28;
            }
        }
        float gone = 1.0 - smoothstep(0.45, 0.95, depth);
        col += (mix(deep * 1.6, hot, clamp(best, 0.0, 1.0)) * best + hot * tail) * gone;
    }
    col = 1.0 - exp(-col * 1.55);

    // Clearing: each cell bends the window behind it, then lets go.
    float cover = 1.0;
    if (clearing > 0.0) {
        float ct = away * 0.092 + rn * 0.24, k = clamp((clearing * 1.62 - ct) / 0.42, 0.0, 1.0);
        float kk = k * k * (3.0 - 2.0 * k);
        vec2 q = sp * mix(1.10, 1.0, clearing);
        q += (g * 0.085 + n.xy * 0.02) * (1.0 - kk) * (1.0 - kk * 0.3);
        float flare = k * (1.0 - k) * 4.0;
        col = mix(col, windowAt(q, aspect) * mix(0.55, 1.0, kk), smoothstep(0.0, 0.55, k));
        col += (mix(deep * 1.3, hot, ed) * ln * 1.5 + deep * gw * 1.5) * flare * ed * 1.25;
        col += deep * flare * bev * 0.22;
        // The window itself is underneath by now, so it is uncovered and not copied.
        cover = 1.0 - smoothstep(0.86, 1.0, clearing);
    }
    col += (hash(at * 0.013 + time) - 0.5) * 0.012 * (1.0 - clearing);

    vec2 past = abs(at - 0.5 * area) - 0.5 * area + corner;
    float outside = length(max(past, 0.0)) + min(max(past.x, past.y), 0.0) - corner;
    cover *= clamp(0.5 - outside, 0.0, 1.0) * qt_Opacity;
    fragColor = vec4(clamp(col, 0.0, 1.0) * cover, cover);
}
