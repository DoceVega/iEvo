# Architecture

```
┌──────────────── iOS app (Swift) ────────────────┐
│ SwiftUI: controls, inspector, charts, lab        │
│ Metal renderer          SimEngine (sim thread)   │
└───────────────────────────┬──────────────────────┘
                            │ C interface: core/include/ievo.h
┌───────────────────────────┴──────────────────────┐
│ Core (C++17, no dependencies)                     │
│ genome → development → body + brain → world       │
└───────────────────────────────────────────────────┘
          also built as: ievo_run, ievo_tests, flight_probe
```

| File | Responsibility |
|---|---|
| `core/src/math.hpp` | Portable sin/atan2/tanh and RNG |
| `core/src/genome.*` | Genome, mutation, crossover, distance |
| `core/src/body.*` | Development, physics, fluid forces, neural modules |
| `core/src/world.*` | Terrain, food, energy, reproduction, species, lineage |
| `core/src/serialize.cpp` | Versioned save format |
| `core/src/capi.cpp` | The only surface the app sees |
| `app/Sources` | Interface; holds no simulation logic |

## One tick (1/60 s)

1. Rebuild spatial bins for food and creatures (serial).
2. **Parallel, one task per creature:** sense, run the brain (30 Hz), step physics. A creature
   writes only its own state, so results are identical for any thread count.
3. Serial, in a fixed order: metabolism, feeding, biting, death.
4. Serial: reproduction, food regrowth, extinction guard.
5. Every 10 s: a statistics sample.

## Determinism

Same seed and settings give the same world on x86-64 and arm64, with gcc and Clang. This needs:
no `libm` transcendentals (own polynomials), no fused multiply-add (`-ffp-contract=off`), a fully
specified RNG, random draws sequenced in separate statements, and no iteration over unordered
containers where order matters. A golden-hash test checks it. Changing any simulation code changes
the hash; update `GOLDEN` in `CMakeLists.txt` deliberately.

## Threading in the app

One simulation thread owns the world behind a lock, fanning out to a small worker pool. After
steps it publishes a copy of positions for the renderer, so drawing never waits on a step.
Inspector queries take the lock briefly between steps.

## Memory

Lineage records are reference counted: a dead creature stays only while it has recorded
descendants. The tree follows the first parent; the second parent is noted but not retained.

## Extending

- New sense or action: add an input or output in `genome.hpp` and fill or read it in
  `World::senseAndAct`. Old saves then need a version bump.
- New body property: a field in `PartGene`, a mutation case, its use in `develop`, serialization.
- New environment: `buildTerrain`, `buildFood`, `Env`.
