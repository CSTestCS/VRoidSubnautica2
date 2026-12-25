// VRM 0.x / 1.0 loader. Produces a flat, engine-independent avatar.
#pragma once
#include "math3.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct VrmImage { std::vector<uint8_t> bytes; std::string name; };
struct VrmMaterial {
    std::string name;
    int baseTex = -1, normalTex = -1;           // indices into images
    float color[4] = {1, 1, 1, 1};              // linear factor
    float cutoff = 0.5f;
    int alpha = 0;                              // 0 opaque, 1 mask, 2 blend
    bool doubleSided = false;
};
struct VrmBone { std::string name; int parent = -1; V3 pos; Quat rot; };  // rest pose, model space
struct VrmVertex { V3 pos, nrm; float u, v; int bone[4]; float w[4]; };
struct VrmSection { int material; std::vector<VrmVertex> verts; std::vector<int> tris; };
struct VrmCollider { int bone; V3 a, b; double radius; };                 // offsets in bone-local rest axes
struct VrmSpring {
    int bone, child;                            // child < 0: virtual tail
    V3 tail;                                    // rest tail offset (model space, relative to bone)
    double stiffness, gravity, drag, radius; V3 gravityDir;
    std::vector<int> colliders; std::string group;
};
struct VrmConstraint { int bone, source, kind; V3 axis; double weight; };    // kind 0 rotation, 1 roll, 2 aim; axis in model space at rest
struct MorphDelta { int section, vertex; V3 d; };
struct VrmModel {
    std::string title, author, error; bool vrm1 = false;
    std::vector<VrmImage> images;
    std::vector<VrmMaterial> materials;
    std::vector<VrmBone> bones;                 // parents always precede children
    std::map<std::string, int> human;           // VRM humanoid name (0.x thumb names normalised to 1.0) -> bone
    std::vector<VrmSection> sections;           // one per material
    std::vector<VrmCollider> colliders;
    std::vector<VrmSpring> springs;             // parents precede children
    std::vector<VrmConstraint> constraints;
    std::vector<MorphDelta> blink;
    double height = 160;                        // cm, top of skull, hair excluded
    void scale(double s);
};
bool loadVrm(const std::vector<uint8_t>& file, VrmModel& out);
