// Material presets: how each fabric looks dry and wet, and how it moves.
#pragma once
#include "vrm.h"
enum class Weave { None, Plain, Twill, Knit, Satin, Pile, Grain, Pebble, Strand, Pores, Brushed };
struct Fabric {
    const char *id, *name, *group;
    // look
    double rough, roughWet;      // surface roughness dry / soaked
    double darken;               // albedo multiplier when soaked (water fills the pores, light gets trapped)
    double metallic, sheen;      // sheen = fuzzy fibre highlight, flattened by water
    Weave weave; double weaveScale, weaveDepth;
    double sheerDry, sheerWet;   // how much shows through on arms and legs
    // physics
    double absorb;               // grams of water held per gram of fibre
    double density;              // fibre density g/cm3, sets how slowly it sinks
    double dryTime;              // seconds until dry in warm air
    double stiff;                // stiffness relative to the avatar's own setting
    double drag;                 // water drag relative to hair
};
const std::vector<Fabric>& fabrics();
const Fabric& fabric(const std::string& id);
std::string guessFabric(const std::string& materialName);  // sensible default from VRoid material names
bool isSkinLike(const std::string& fabricId);

struct WetLook { double tint, rough, sheen, normal, sheer; };
WetLook wetLook(const Fabric& f, double wet, bool allowSheer);  // wet: 0 dry .. 1 soaked

struct Bitmap { int w = 0, h = 0; std::vector<uint8_t> px; };   // RGBA8
struct BakedMaps { Bitmap color, normal, orm; };                 // color sRGB, others linear
// limbMask: how strongly each texel may turn sheer (see limbMask()).
bool decodeImage(const std::vector<uint8_t>& bytes, int maxSize, Bitmap& out);
Bitmap bakeSheer(const Bitmap& color, const Bitmap& mask, const float skin[3], double amount);
void bakeSurface(const Fabric& f, const Bitmap* avatarNormal, int size, double texelsPerCm, Bitmap& normal, Bitmap& orm);
// White on arms and legs, black over chest, hips and groin, which always stay lined and opaque.
Bitmap limbMask(const VrmModel& m, const VrmSection& s, int size);
double texelDensity(const VrmSection& s, int size);              // average texels per cm of surface
std::vector<uint8_t> encodePng(const Bitmap& b);
void linearToSrgb(Bitmap& b);
