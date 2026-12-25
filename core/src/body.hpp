// Phenotype: development of the body graph, articulated particle physics (XPBD),
// fluid forces and the per-segment copies of the neural module.
#pragma once
#include <vector>
#include "genome.hpp"

namespace ievo {

struct Particle {
    Vec2 p, prev, v;
    float mass = 0, invMass = 0, radius = 0.03f, grip = 0.7f;
    uint8_t contact = 0;
};

struct Segment {
    int a = 0, b = 0;       // a = near (joint) end, b = far end
    int parent = -1;        // parent segment
    int gene = 0;           // index into genome.parts
    float length = 0.2f, adultLength = 0.2f, thickness = 0.05f, span = 0, mass = 0, density = 0.9f;
    float armor = 0, spike = 0, coat = 0;
    float phase = 0;
    // Wing stroke out of the screen plane (a mirrored pair beats together): angle, rate,
    // target and the muscle torque available. Only meaningful for wide membranes.
    float flap = 0, flapRate = 0, flapTarget = 0, flapTorque = 0;
    uint8_t depth = 0;
};

struct Joint {
    int o = 0, j = 0, c = 0;  // far end of parent bone, shared joint, child end
    int segment = 0;
    float rest = 0, range = 0.5f, maxTorque = 1, strength = 1, target = 0, lambda = 0, lastAngle = 0, velocity = 0;
};

struct World;

struct Body {
    std::vector<Particle> particles;
    std::vector<Segment> segments;
    std::vector<Joint> joints;
    float adultMass = 0, mass = 0, membraneArea = 0, eyeRange = 1;
    float surface = 0, coat = 0, armor = 0, spike = 0;  // skin area (m^2) and area-weighted organ levels
    float work = 0;  // muscle energy used since last collected
    Vec2 center() const;
    Vec2 velocity() const;
};

Body develop(const Genome& g, Vec2 origin, float scale);
void setGrowth(Body& b, float scale);

struct Env {
    const float* heights = nullptr;  // periodic heightfield
    int cells = 0;
    float cellSize = 0.25f, width = 0, waterLevel = 0, gravity = 9.81f, airDensity = 1.2f;
    Vec2 wind;
    float originX = 0;  // body-local coordinates keep float precision independent of position
    float thermalFrom = 0, thermalTo = 0, thermal = 0;  // rising air over part of the world
    Vec2 windAt(float x) const;
    float height(float x) const;
    Vec2 normal(float x) const;
};

void stepBody(Body& b, const Env& env, float dt, int substeps);

struct Brain {
    struct Link { int from, to; float weight, plasticity; };
    int nodeCount = 0;               // inputs + outputs + hidden
    std::vector<float> bias;
    std::vector<Link> links;
    std::vector<float> state;        // segments * nodeCount
    std::vector<float> weights;      // segments * links: lifetime-learned copies
    void build(const Genome& g, int segments);
    // inputs: kInputs values for one segment. Returns pointer to its kOutputs outputs.
    const float* think(int segment, const float* inputs, bool learn);
};

}  // namespace ievo
