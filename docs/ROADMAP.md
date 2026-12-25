# Roadmap

Version 2 added temperature, day and night, evolving plants, body contact, predation defences
and disease. Next: measure speed on a real iPhone, make cold regions livable, fix sky artifacts.

## State of the original milestones

| # | Milestone | State |
|---|---|---|
| 1 | Artificial life foundation | Done |
| 2 | Morphological evolution | Done: segment count, limbs, proportions, membranes evolve |
| 3 | Neuroevolution | Done: modular NEAT-style brain per segment |
| 4 | Locomotion | Working: crawling, hopping, swimming emerge. Refined running and clear gaits are not established |
| 5 | Advanced adaptation | Physics supports gliding and flight; **neither has evolved** |
| 6 | Ecosystem complexity | Basic: niches, predation, carrion, seasons, wind |
| 7 | Laboratory interface | First version; not yet tried on a real phone |

## Next, in order

1. **Phone feedback:** speed, heat, touch targets, readability.
2. **Measure before adding:** MODES-style metrics, evolutionary activity, replicate batches in CI.
3. **A road to flight:** food and danger that reward slowing a fall (tall trees, canopy, predators
   on the ground); check that intermediate membranes pay for themselves. No bonus for flying.
4. **Ecology:** body-to-body collision, evolving plants, day and night, temperature, migration
   barriers that open and close.
5. **Morphology:** grasping (climbing), more joint types, sensor placement, a CPPN for per-segment
   variation.
6. **Brains:** memory neurons, more message channels, better-tested plasticity.
7. **Interface:** branching lineage tree, side-by-side generations, event log of new body plans.

Dependencies: 2 before judging 3–6. 4 before meaningful predation arms races.

## Testing strategy

- Unit and physics tests in `core/tests/tests.cpp`: math, genome limits, momentum, no-launch and
  no-free-power exploits, gliding, powered flight, buoyancy, thread and save determinism, lineage
  integrity, C interface.
- Golden hash across compilers and CPU types in CI.
- Experiments with `ievo_run`; claims need several seeds and a control.
- App: CI compiles it and takes simulator screenshots. There are no UI tests yet.
