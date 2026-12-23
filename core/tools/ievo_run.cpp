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
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    World w(cfg);
    std::printf("time_s,pop,species,bodyplans,segments,mass,membrane,diet,air,water,speed,maxgen,births,reseeds,random,wall_s\n");
    auto start = std::chrono::steady_clock::now();
    int chunk = (int)(every / kDt);
    for (float t = 0; t < minutes * 60; t += every) {
        w.step(chunk);
        Sample s = w.measure();
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("%.0f,%.0f,%.0f,%.0f,%.2f,%.2f,%.3f,%.2f,%.3f,%.2f,%.3f,%.0f,%u,%u,%u,%.1f\n", w.time,
                    s.population, s.species, s.bodyPlans, s.segments, s.mass, s.membrane, s.diet, s.airborne,
                    s.aquatic, s.speed, s.generation, w.births, w.reseeds, w.randomFounders, wall);
        std::fflush(stdout);
    }
    std::map<std::string, int> labels;
    for (auto& c : w.creatures) labels[World::behaviourName(*c)]++;
    std::fprintf(stderr, "behaviour at end:\n");
    for (auto& kv : labels) std::fprintf(stderr, "  %-28s %d\n", kv.first.c_str(), kv.second);
}
