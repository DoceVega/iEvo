// Headless experiment runner. Prints one CSV row per interval.
//   ievo_run --seed 3 --minutes 60 --every 60 [--threads 2] [--no-learning] [--asexual]
//            [--no-grace] [--no-bank] [--food 1.0] [--mutation 1.0]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "../src/world.hpp"

using namespace ievo;

int main(int argc, char** argv) {
    Config cfg;
    float minutes = 10, every = 60;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&] { return i + 1 < argc ? argv[++i] : "0"; };
        if (a == "--seed") cfg.seed = std::strtoull(val(), nullptr, 10);
        else if (a == "--minutes") minutes = (float)std::atof(val());
        else if (a == "--every") every = (float)std::atof(val());
        else if (a == "--threads") cfg.threads = std::atoi(val());
        else if (a == "--food") cfg.foodDensity = (float)std::atof(val());
        else if (a == "--mutation") cfg.mutationRate = (float)std::atof(val());
        else if (a == "--no-learning") cfg.lifetimeLearning = 0;
        else if (a == "--asexual") cfg.sexual = 0;
        else if (a == "--no-grace") cfg.juvenileGrace = 0;
        else if (a == "--no-bank") cfg.seedBank = 0;
        else if (a == "--no-predation") cfg.predation = 0;
        else if (a == "--no-climate") cfg.climate = 0;
        else if (a == "--no-disasters") cfg.disasters = 0;
        else if (a == "--no-disease") cfg.disease = 0;
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    World w(cfg);
    std::printf("time_s,pop,species,bodyplans,segments,mass,membrane,diet,air,water,speed,maxgen,births,reseeds,random,armor,spike,coat,jaw,night,camo,plants,ptox,ptough,pheight,starved,eaten,cold,heat,sick,poison,old,disaster,wall_s\n");
    auto start = std::chrono::steady_clock::now();
    int chunk = (int)(every / kDt);
    for (float t = 0; t < minutes * 60; t += every) {
        w.step(chunk);
        Sample s = w.measure();
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("%.0f,%.0f,%.0f,%.0f,%.2f,%.2f,%.3f,%.2f,%.3f,%.2f,%.3f,%.0f,%u,%u,%u,", w.time,
                    s.population, s.species, s.bodyPlans, s.segments, s.mass, s.membrane, s.diet, s.airborne,
                    s.aquatic, s.speed, s.generation, w.births, w.reseeds, w.randomFounders);
        std::printf("%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.0f,%.2f,%.2f,%.2f", s.armor, s.spike, s.coat, s.jaw, s.night,
                    s.camouflage, s.plants, s.plantToxin, s.plantTough, s.plantHeight);
        for (int i = 0; i < kCauses; i++) std::printf(",%u", w.died[i]);
        std::printf(",%.1f\n", wall);
        std::fflush(stdout);
    }
    std::fprintf(stderr, "by region (n, mass, coat, armor, spike, diet, jaw, camouflage):\n");
    const char* names[kBiomes] = {"meadow", "lake", "cliffs", "snow", "sea", "desert", "forest"};
    for (int b = 0; b < kBiomes; b++) {
        float n = 0, mass = 0, coat = 0, armor = 0, spike = 0, diet = 0, jaw = 0, camo = 0;
        for (auto& c : w.creatures) {
            if ((int)regionAt(c->center.x).biome != b) continue;
            n++;
            mass += c->body.adultMass;
            coat += c->body.coat;
            armor += c->body.armor;
            spike += c->body.spike;
            diet += c->genome.traits.diet;
            jaw += c->genome.traits.jaw;
            camo += w.camouflage(c->genome, c->center.x);
        }
        float d = n > 0 ? n : 1;
        std::fprintf(stderr, "  %-7s %3.0f %.2f %.3f %.3f %.3f %.2f %.2f %.2f\n", names[b], n, mass / d, coat / d,
                     armor / d, spike / d, diet / d, jaw / d, camo / d);
    }
    std::map<std::string, int> labels;
    for (auto& c : w.creatures) labels[World::behaviourName(*c)]++;
    std::fprintf(stderr, "behaviour at end:\n");
    for (auto& kv : labels) std::fprintf(stderr, "  %-28s %d\n", kv.first.c_str(), kv.second);
}
