#include "fabric.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../../third_party/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../../third_party/stb_image_write.h"
#include <cstring>

const std::vector<Fabric>& fabrics() {
    using W = Weave;
    static const std::vector<Fabric> f = {
        // id          name                       group    rough wetR  dark  met  sheen weave       scale depth sheerD/W   absorb dens  dry   stiff drag
        {"skin",      "Skin - natural",           "Skin",  .52, .24, .93, 0,   0,   W::Pores,    .10, .10, 0,   0,    .02, 1.05,  45, 1.0, 1.0},
        {"skin_matte","Skin - matte",             "Skin",  .70, .30, .94, 0,   0,   W::Pores,    .10, .06, 0,   0,    .02, 1.05,  45, 1.0, 1.0},
        {"face",      "Face detail (no texture)", "Skin",  .60, .30, .97, 0,   0,   W::None,     0,   0,   0,   0,    .02, 1.05,  45, 1.0, 1.0},
        {"eye",       "Eye - glossy",             "Skin",  .12, .08, 1.0, 0,   0,   W::None,     0,   0,   0,   0,    0,   1.05,  10, 1.0, 1.0},
        {"hair",      "Hair - natural",           "Hair",  .48, .20, .58, 0,   .15, W::Strand,   .06, .35, 0,   0,    .45, 1.32, 240, 1.0, 1.0},
        {"hair_silky","Hair - silky",             "Hair",  .30, .16, .62, 0,   .05, W::Strand,   .05, .20, 0,   0,    .35, 1.32, 200, 1.1, .9},
        {"hair_coarse","Hair - coarse",           "Hair",  .68, .26, .55, 0,   .25, W::Strand,   .09, .55, 0,   0,    .60, 1.32, 300, 1.2, 1.2},
        {"cotton",    "Cotton jersey",            "Fabric",.88, .42, .60, 0,   .20, W::Knit,     .07, .30, 0,   .22, 2.2, 1.52, 220, .9,  1.3},
        {"cotton_thin","Thin cotton shirt",       "Fabric",.82, .32, .68, 0,   .12, W::Plain,    .05, .20, 0,   .55, 1.8, 1.52, 140, .8,  1.6},
        {"linen",     "Linen",                    "Fabric",.85, .38, .62, 0,   .10, W::Plain,    .10, .50, .03, .40, 1.9, 1.50, 150, 1.1, 1.4},
        {"denim",     "Denim",                    "Fabric",.90, .48, .50, 0,   .08, W::Twill,    .11, .60, 0,   0,   1.6, 1.52, 420, 2.2, 1.0},
        {"canvas",    "Canvas",                   "Fabric",.92, .50, .55, 0,   .05, W::Plain,    .16, .65, 0,   0,   1.3, 1.52, 360, 2.4, 1.0},
        {"wool",      "Wool knit",                "Fabric",.96, .58, .56, 0,   .55, W::Knit,     .35, .95, 0,   0,   2.8, 1.31, 480, 1.2, 1.6},
        {"fleece",    "Fleece",                   "Fabric",.98, .62, .70, 0,   .70, W::Pile,     .20, .70, 0,   0,   1.9, 1.38, 200, 1.0, 1.7},
        {"velvet",    "Velvet",                   "Fabric",.80, .40, .48, 0,   1.0, W::Pile,     .06, .30, 0,   0,   1.7, 1.45, 320, 1.1, 1.3},
        {"silk",      "Silk",                     "Fabric",.36, .20, .70, 0,   .30, W::Satin,    .05, .12, 0,   .60, 1.1, 1.34, 110, .6,  1.8},
        {"satin",     "Satin",                    "Fabric",.26, .18, .68, 0,   .20, W::Satin,    .06, .15, 0,   .25, .8,  1.38, 120, .8,  1.6},
        {"chiffon",   "Chiffon (sheer)",          "Fabric",.60, .24, .82, 0,   .10, W::Plain,    .05, .20, .25, .80, 1.0, 1.38,  80, .45, 2.4},
        {"spandex",   "Swimwear / spandex",       "Fabric",.55, .25, .80, 0,   .06, W::Knit,     .04, .15, 0,   0,   .45, 1.20,  70, 1.4, 1.0},
        {"nylon",     "Nylon shell",              "Fabric",.45, .22, .90, 0,   0,   W::Plain,    .04, .15, 0,   0,   .10, 1.14,  40, 1.3, 1.4},
        {"neoprene",  "Neoprene wetsuit",         "Fabric",.72, .28, .86, 0,   0,   W::Pebble,   .08, .20, 0,   0,   .20, 1.02, 160, 2.5, .8},
        {"leather",   "Leather",                  "Solid", .50, .30, .72, 0,   0,   W::Grain,    .22, .55, 0,   0,   .30, 1.25, 600, 2.6, .8},
        {"patent",    "Patent leather / vinyl",   "Solid", .12, .08, .97, 0,   0,   W::None,     0,   0,   0,   0,   .01, 1.30,  25, 2.4, .8},
        {"rubber",    "Rubber",                   "Solid", .65, .28, .95, 0,   0,   W::Pebble,   .15, .20, 0,   0,   .01, 1.20,  30, 3.0, .8},
        {"plastic",   "Plastic",                  "Solid", .35, .15, .98, 0,   0,   W::None,     0,   0,   0,   0,   0,   1.20,  20, 3.0, .8},
        {"metal",     "Polished metal",           "Solid", .22, .12, 1.0, 1,   0,   W::Brushed,  .05, .10, 0,   0,   0,   7.80,  15, 4.0, .5},
    };
    return f;
}
const Fabric& fabric(const std::string& id) { for (auto& f : fabrics()) if (id == f.id) return f; return fabric("cotton"); }
bool isSkinLike(const std::string& id) { return id == "skin" || id == "skin_matte" || id == "face" || id == "eye"; }
std::string guessFabric(const std::string& name) {
    std::string n; for (char c : name) n += (char)tolower((unsigned char)c);
    auto has = [&](std::initializer_list<const char*> l) { for (auto s : l) if (n.find(s) != std::string::npos) return true; return false; };
    if (has({"iris", "eyewhite", "highlight", "eyeextra"})) return "eye";
    if (has({"_face", "facemouth", "brow", "lash", "eyeline", "eyelid"})) return "face";
    if (has({"skin"})) return "skin";
    if (has({"hair"})) return "hair";
    if (has({"shoes", "boots", "belt", "leather"})) return "leather";
    if (has({"socks", "stocking", "tights", "swim", "underwear", "inner"})) return "spandex";
    if (has({"denim", "jeans"})) return "denim";
    if (has({"skirt", "bottoms", "pants"})) return "canvas";
    if (has({"onepiece", "dress"})) return "satin";
    if (has({"metal", "ring", "earring", "buckle", "glasses", "accessory"})) return "plastic";
    return "cotton";
}
WetLook wetLook(const Fabric& f, double wet, bool allowSheer) {
    // The surface film appears almost immediately; colour deepens as the fibres fill.
    double w = clamp01(wet), film = smooth01(w * 2.2), soak = smooth01(w * 1.25);
    return {1 + (f.darken - 1) * soak, f.rough + (f.roughWet - f.rough) * film, f.sheen * (1 - film), 1 - 0.45 * soak * (f.absorb > 0.3 ? 1 : 0.3),
            allowSheer ? f.sheerDry + (f.sheerWet - f.sheerDry) * soak : 0};
}

// ------------------------------------------------------------------ images
bool decodeImage(const std::vector<uint8_t>& b, int maxSize, Bitmap& o) {
    int w, h, n; if (b.empty() || !stbi_info_from_memory(b.data(), (int)b.size(), &w, &h, &n) || w > 16384 || h > 16384) return false;
    uint8_t* p = stbi_load_from_memory(b.data(), (int)b.size(), &w, &h, &n, 4); if (!p) return false;
    o.w = w; o.h = h; o.px.assign(p, p + (size_t)w * h * 4); stbi_image_free(p);
    while (std::max(o.w, o.h) > maxSize && o.w > 1 && o.h > 1) {  // alpha-weighted halving avoids dark fringes
        Bitmap s; s.w = o.w / 2; s.h = o.h / 2; s.px.resize((size_t)s.w * s.h * 4);
        for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) {
            int c[3] = {}, a = 0, raw[3] = {};
            for (int k = 0; k < 4; k++) { const uint8_t* q = &o.px[((size_t)(y * 2 + k / 2) * o.w + x * 2 + k % 2) * 4]; a += q[3]; for (int i = 0; i < 3; i++) { c[i] += q[i] * q[3]; raw[i] += q[i]; } }
            uint8_t* d = &s.px[((size_t)y * s.w + x) * 4]; for (int i = 0; i < 3; i++) d[i] = (uint8_t)(a ? c[i] / a : raw[i] / 4); d[3] = (uint8_t)(a / 4);
        }
        o = std::move(s);
    }
    return true;
}
std::vector<uint8_t> encodePng(const Bitmap& b) {
    std::vector<uint8_t> o; stbi_write_png_compression_level = 1; stbi_write_force_png_filter = 1;
    stbi_write_png_to_func([](void* c, void* d, int n) { auto* v = (std::vector<uint8_t>*)c; v->insert(v->end(), (uint8_t*)d, (uint8_t*)d + n); }, &o, b.w, b.h, 4, b.px.data(), b.w * 4);
    return o;
}
static double toLin(double c) { return c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4); }
static double toSrgb(double c) { return c <= .0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - .055; }
void linearToSrgb(Bitmap& b) {
    uint8_t t[256]; for (int i = 0; i < 256; i++) t[i] = (uint8_t)std::lround(toSrgb(i / 255.0) * 255);
    for (size_t i = 0; i < b.px.size(); i++) if (i % 4 != 3) b.px[i] = t[b.px[i]];
}
Bitmap bakeSheer(const Bitmap& c, const Bitmap& m, const float skin[3], double amt) {
    Bitmap o = c; if (amt <= 0 || !m.w) return o;
    double lin[256]; for (int i = 0; i < 256; i++) lin[i] = toLin(i / 255.0);
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
        size_t i = ((size_t)y * c.w + x) * 4; double lum = .3 * lin[c.px[i]] + .6 * lin[c.px[i + 1]] + .1 * lin[c.px[i + 2]];
        double k = amt * smooth01(.02 + lum * 3.5) * m.px[(((size_t)y * m.h / c.h) * m.w + x * m.w / c.w) * 4] / 255.0; if (k <= 0) continue;
        // Light passes through cloth, bounces off skin and passes back, so skin is tinted by the cloth.
        for (int e = 0; e < 3; e++) { double cl = lin[c.px[i + e]]; o.px[i + e] = (uint8_t)std::lround(clamp01(toSrgb(cl * (1 - k) + skin[e] * (0.45 + 0.55 * std::sqrt(cl)) * k)) * 255); }
    }
    return o;
}

// ------------------------------------------------------------------ weave
static double hash(int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffff) / 65535.0; }
static double noise(double x, double y, int px, int py) {  // tileable value noise
    int xi = (int)std::floor(x), yi = (int)std::floor(y); double fx = smooth01(x - xi), fy = smooth01(y - yi);
    auto h = [&](int a, int b) { return hash(((a % px) + px) % px, ((b % py) + py) % py); };
    return (h(xi, yi) * (1 - fx) + h(xi + 1, yi) * fx) * (1 - fy) + (h(xi, yi + 1) * (1 - fx) + h(xi + 1, yi + 1) * fx) * fy;
}
static double weaveHeight(Weave w, double u, double v, int cu, int cv) {  // u,v in thread cells
    const double pi = 3.14159265358979; double fu = u - std::floor(u), fv = v - std::floor(v); int iu = (int)std::floor(u), iv = (int)std::floor(v);
    switch (w) {
        case Weave::Plain: { bool over = (iu + iv) & 1; return over ? std::sin(pi * fv) * (.6 + .4 * std::sin(pi * fu)) : std::sin(pi * fu) * (.6 + .4 * std::sin(pi * fv)) * .8; }
        case Weave::Twill: { int k = ((iu + iv) % 4 + 4) % 4; return (k < 2 ? 1.0 : .45) * std::sin(pi * fu) * (.7 + .3 * std::sin(pi * fv)); }
        case Weave::Knit: { double s = fu < .5 ? fu * 2 : 2 - fu * 2; double t = v + s * .7; t -= std::floor(t); return std::pow(std::sin(pi * t), .7) * (.35 + .65 * std::sin(pi * s * .9 + .15)); }
        case Weave::Satin: return .6 + .4 * std::sin(pi * fv) * (((iu + iv * 3) % 5) ? 1 : .5);
        case Weave::Pile: return noise(u, v, cu, cv) * .6 + noise(u * 2, v * 2, cu * 2, cv * 2) * .4;
        case Weave::Grain: { double a = noise(u, v, cu, cv), b = noise(u * 2, v * 2, cu * 2, cv * 2); return 1 - std::fabs(a - .5) * -1.2 - std::pow(1 - std::fabs(a * .65 + b * .35 - .5) * 2, 6) * .9; }
        case Weave::Pebble: { double d = std::hypot(fu - .5, fv - .5); return std::max(0.0, 1 - d * 1.8); }
        case Weave::Strand: return noise(u, v * .04, cu, std::max(1, (int)(cv * .04))) * .7 + noise(u * 3, v * .08, cu * 3, std::max(1, (int)(cv * .08))) * .3;
        case Weave::Pores: return 1 - std::pow(noise(u * 2, v * 2, cu * 2, cv * 2), 5);
        case Weave::Brushed: return noise(u * .05, v, std::max(1, (int)(cu * .05)), cv);
        default: return .5;
    }
}
void bakeSurface(const Fabric& f, const Bitmap* an, int size, double tpc, Bitmap& nm, Bitmap& orm) {
    nm.w = nm.h = orm.w = orm.h = size; nm.px.assign((size_t)size * size * 4, 255); orm.px.assign((size_t)size * size * 4, 255);
    // Threads too fine for the texture are widened to what it can hold and flattened by the same ratio,
    // which is what distance does to real cloth and keeps the surface from shimmering.
    double want = f.weaveScale * std::max(tpc, 1.0), cell = std::max(want, 4.0), depth = f.weaveDepth * std::clamp(want / cell, .12, 1.0) * .8; int cells = std::max(2, (int)std::lround(size / cell / 4) * 4);
    std::vector<float> h((size_t)size * size, .5f);
    if (f.weave != Weave::None) for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) h[(size_t)y * size + x] = (float)weaveHeight(f.weave, (x + .5) * cells / size, (y + .5) * cells / size, cells, cells);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        auto H = [&](int a, int b) { return (double)h[(size_t)((b + size) % size) * size + (a + size) % size]; };
        double dx = (H(x - 1, y) - H(x + 1, y)) * depth, dy = (H(x, y - 1) - H(x, y + 1)) * depth;
        if (an && an->w) { const uint8_t* q = &an->px[((size_t)(y * an->h / size) * an->w + x * an->w / size) * 4]; double nx = q[0] / 127.5 - 1, ny = 1 - q[1] / 127.5, nz = std::max(.2, q[2] / 127.5 - 1); dx += nx / nz; dy += ny / nz; }  // glTF green points up, Unreal's points down
        V3 n = norm({dx, dy, 1}); size_t i = ((size_t)y * size + x) * 4;
        nm.px[i] = (uint8_t)std::lround((n.x * .5 + .5) * 255); nm.px[i + 1] = (uint8_t)std::lround((n.y * .5 + .5) * 255); nm.px[i + 2] = (uint8_t)std::lround((n.z * .5 + .5) * 255);
        double cavity = f.weave == Weave::None ? 1 : 1 - (1 - std::clamp((double)h[(size_t)y * size + x], 0.0, 1.0)) * depth * .35;
        // R occlusion, G roughness variation around 1 (scaled by RoughnessFactor), B metallic
        orm.px[i] = (uint8_t)std::lround(clamp01(cavity) * 255); orm.px[i + 1] = (uint8_t)std::lround(clamp01(1 - (cavity - .8) * .25) * 255); orm.px[i + 2] = 255;
    }
}

// ------------------------------------------------------------------ sheerness mask
Bitmap limbMask(const VrmModel& m, const VrmSection& s, int size) {
    std::vector<char> limb(m.bones.size(), 0);
    for (auto n : {"leftLowerArm", "rightLowerArm", "leftUpperArm", "rightUpperArm", "leftLowerLeg", "rightLowerLeg"}) if (auto i = m.human.find(n); i != m.human.end()) limb[i->second] = 1;
    for (size_t b = 0; b < m.bones.size(); b++) if (!limb[b] && m.bones[b].parent >= 0 && limb[m.bones[b].parent]) limb[b] = 1;  // cuffs, sleeves, hands
    Bitmap o; o.w = o.h = size; o.px.assign((size_t)size * size * 4, 0); std::vector<float> acc((size_t)size * size, -1);
    auto wt = [&](const VrmVertex& v) { double w = 0; for (int k = 0; k < 4; k++) if (v.w[k] > 0 && limb[v.bone[k]]) w += v.w[k]; return smooth01((w - .5) * 2); };
    for (size_t t = 0; t < s.tris.size(); t += 3) {
        const VrmVertex* v[3]; double w[3], x[3], y[3]; for (int e = 0; e < 3; e++) { v[e] = &s.verts[s.tris[t + e]]; w[e] = wt(*v[e]); x[e] = v[e]->u * size; y[e] = v[e]->v * size; }
        double ar = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (std::fabs(ar) < 1e-9 || std::fabs(ar) > 4.0 * size * size) continue;
        int x0 = (int)std::floor(std::min({x[0], x[1], x[2]})) - 1, x1 = (int)std::ceil(std::max({x[0], x[1], x[2]})) + 1, y0 = (int)std::floor(std::min({y[0], y[1], y[2]})) - 1, y1 = (int)std::ceil(std::max({y[0], y[1], y[2]})) + 1;
        if (x1 - x0 > size * 2 || y1 - y0 > size * 2) continue;
        for (int py = y0; py <= y1; py++) for (int px = x0; px <= x1; px++) {
            double a = ((x[1] - px - .5) * (y[2] - py - .5) - (x[2] - px - .5) * (y[1] - py - .5)) / ar, b = ((x[2] - px - .5) * (y[0] - py - .5) - (x[0] - px - .5) * (y[2] - py - .5)) / ar, c = 1 - a - b;
            if (a < -.05 || b < -.05 || c < -.05) continue;
            // Texels shared by mirrored or overlapping parts take the most opaque answer.
            float& q = acc[(size_t)((py % size + size) % size) * size + (px % size + size) % size]; float val = (float)clamp01(a * w[0] + b * w[1] + c * w[2]); q = q < 0 ? val : std::min(q, val);
        }
    }
    for (size_t i = 0; i < acc.size(); i++) o.px[i * 4] = (uint8_t)(std::max(0.f, acc[i]) * 255);
    return o;
}
double texelDensity(const VrmSection& s, int size) {
    double uv = 0, area = 0;
    for (size_t t = 0; t < s.tris.size(); t += 3) { auto &a = s.verts[s.tris[t]], &b = s.verts[s.tris[t + 1]], &c = s.verts[s.tris[t + 2]];
        area += len(cross(b.pos - a.pos, c.pos - a.pos)) / 2; uv += std::fabs((double)(b.u - a.u) * (c.v - a.v) - (double)(c.u - a.u) * (b.v - a.v)) / 2; }
    return area > 1e-6 ? std::sqrt(uv / area) * size : 10;
}
