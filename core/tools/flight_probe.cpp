// Is powered flight physically reachable inside the genome's limits? An evolutionary search over
// winged bodies driven by open-loop sine waves in still air. Not part of the ecosystem:
// nothing found here is ever fed back into evolution.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "../src/world.hpp"

using namespace ievo;

int main(int argc, char** argv) {
    int trials = argc > 1 ? std::atoi(argv[1]) : 20000;
    std::vector<float> heights(64, -1000.0f);
    Env e;
    e.heights = heights.data();
    e.cells = 64;
    e.width = 16;
    e.waterLevel = -2000;
    Rng r{99};
    struct Trial {
        Genome g;
        float hz = 3, amp[kMaxSegments], phase[kMaxSegments], wingAmp[kMaxSegments], wingPhase[kMaxSegments],
              wingBias = 0, score = -1e9f, mass = 0, membrane = 0;
    };
    auto evaluate = [&](Trial& x) {
        Body b = develop(x.g, {8, 0}, 1);
        float startY = 0;
        const int ticks = 1500, settle = 300;  // 20 s measured, so a dive and pull-up cannot pass
        for (int t = 0; t < ticks; t++) {
            for (size_t j = 0; j < b.joints.size(); j++) {
                Joint& q = b.joints[j];
                q.target = q.rest + q.range * x.amp[j] * dsin(kTau * x.hz * (float)t * kDt + x.phase[j]);
            }
            for (size_t s = 0; s < b.segments.size(); s++)
                b.segments[s].flapTarget =
                    x.wingBias + x.wingAmp[s] * dsin(kTau * x.hz * (float)t * kDt + x.wingPhase[s]);
            stepBody(b, e, kDt, kSubsteps);
            if (t == settle) startY = b.center().y;
        }
        x.score = (b.center().y - startY) / ((float)(ticks - settle) * kDt);
        x.mass = b.mass;
        x.membrane = b.membraneArea;
    };
    auto random = [&] {
        Trial x;
        x.g = randomGenome(r);
        for (int k = 0; k < 8; k++) mutate(x.g, r, 2.0f);
        for (auto& p : x.g.parts) {
            if (r.chance(0.6f)) p.span = r.range(0.2f, 1.4f);
            p.density = r.range(0.35f, 0.7f);
            p.strength = r.range(1.0f, 2.5f);
        }
        x.hz = r.range(1, 8);
        for (int i = 0; i < kMaxSegments; i++) {
            x.amp[i] = r.uni();
            x.phase[i] = r.range(-kPi, kPi);
            x.wingAmp[i] = r.uni();
            x.wingPhase[i] = r.range(-kPi, kPi);
        }
        return x;
    };
    std::vector<Trial> pool;
    for (int i = 0; i < 300; i++) {
        pool.push_back(random());
        evaluate(pool.back());
    }
    for (int n = 300; n < trials; n++) {
        // Tournament selection, then small changes to body and stroke.
        int a = r.below(300), b = r.below(300);
        Trial child = pool[(size_t)(pool[(size_t)a].score > pool[(size_t)b].score ? a : b)];
        if (r.chance(0.5f)) mutate(child.g, r, 0.6f);
        child.hz = clampf(child.hz + r.gauss() * 0.3f, 0.5f, 10);
        for (int i = 0; i < kMaxSegments; i++) {
            if (r.chance(0.2f)) child.amp[i] = clampf(child.amp[i] + r.gauss() * 0.2f, 0, 1);
            if (r.chance(0.2f)) child.phase[i] += r.gauss() * 0.5f;
            if (r.chance(0.2f)) child.wingAmp[i] = clampf(child.wingAmp[i] + r.gauss() * 0.2f, 0, 1);
            if (r.chance(0.2f)) child.wingPhase[i] += r.gauss() * 0.5f;
        }
        evaluate(child);
        size_t worst = 0;
        for (size_t i = 1; i < pool.size(); i++)
            if (pool[i].score < pool[worst].score) worst = i;
        if (child.score > pool[worst].score) pool[worst] = child;
    }
    const Trial* best = &pool[0];
    for (auto& t : pool)
        if (t.score > best->score) best = &t;
    std::printf("evaluations %d: best vertical speed %.2f m/s (mass %.2f kg, membrane %.2f m2, %.1f Hz)\n", trials,
                best->score, best->mass, best->membrane, best->hz);
}
