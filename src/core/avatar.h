// Pose retargeting, water-aware spring physics and CPU skinning.
#pragma once
#include "fabric.h"
#include <functional>

struct SourceBone { std::string name; int parent; Xform ref; };       // game skeleton, reference pose, component space
struct Water { bool inWater = false; double surfaceZ = 1e18; V3 current; };  // world space

struct SkinnedSection { std::vector<V3> pos, nrm, tan, bitan; };

class Avatar {
public:
    VrmModel m;
    std::vector<const Fabric*> fab;       // per section
    double physicsAmount = 1, dryRate = 1; bool matchHands = true, blinkOn = true;

    bool bind(const std::vector<SourceBone>& src, double targetHeight, std::string& why);  // scales the avatar to targetHeight
    void setFabrics(const std::vector<std::string>& ids);              // per section
    void reset() { fresh = true; }
    // src: current pose in component space, same order as bind(). toWorld: component -> world.
    void update(const std::vector<Xform>& src, const Xform& toWorld, const Water& water, double dt);
    void skin(std::vector<SkinnedSection>& out, bool hideHead) const;
    const std::vector<double>& wetness() const { return wet; }         // per section, 0..1
    const std::vector<int>& sourceBones() const { return needed; }     // source bones that are actually read
    V3 bonePos(const char* n) const { auto i = m.human.find(n); return i == m.human.end() ? V3{} : P[i->second]; }
    Quat boneRot(const char* n) const { auto i = m.human.find(n); return i == m.human.end() ? Quat{} : Q[i->second]; }
    const std::vector<V3>& positions() const { return P; }
    static std::map<std::string, int> mapSource(const std::vector<SourceBone>& s);

private:
    struct Sim { V3 tip, vel, root; double absorbed = 0, film = 0; int section = -1; };
    std::map<std::string, int> srcOf;
    std::vector<int> drive; std::vector<Quat> align; std::vector<Xform> srcRef; std::vector<int> needed;
    std::vector<V3> P; std::vector<Quat> Q;                            // current pose, Q is relative to the rest pose
    std::vector<int> springOf, constraintOf;
    struct Body { int bone; V3 a, b; double r; }; std::vector<Body> body; std::vector<std::vector<double>> bodyR;  // torso shape for hair to rest on
    void buildBody(); std::vector<Sim> sim; std::vector<char> headBone;
    std::vector<double> wet, soak, film; std::vector<std::vector<V3>> tangents, bitangents;
    double hipScale = 1, time = 0, blinkT = 2, carry = 0, blinkW = 0; bool fresh = true; Xform lastWorld; std::vector<V3> centre;
    V3 target_[2];
    void ik(const char* side); void pose();
};
