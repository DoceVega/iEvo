# iEvo

An artificial life laboratory for iPhone. Creatures grow bodies from genes, run an evolved neural
network in every body segment, live in a physical 2.5D world, eat, breed, die and speciate. Seven regions, day and night, disasters, evolving plants, predators and disease. There
is no fitness function and there are no creature templates.

## Install on your iPhone from Windows

1. Download `iEvo-unsigned.ipa` from the [latest release](../../releases/tag/latest).
2. Install [Sideloadly](https://sideloadly.io) with Apple's desktop versions of iTunes and iCloud
   (not the Microsoft Store versions).
3. Plug in the iPhone, drop the IPA into Sideloadly, enter your Apple ID, press Start.
4. On the phone: Settings → Privacy & Security → **Developer Mode** on (it restarts), then
   Settings → General → VPN & Device Management → trust your Apple ID.

Needs iOS 17 or later. With a free Apple ID the app stops opening after 7 days: sideload it again
(do not delete it first) to renew. You can have 3 sideloaded apps at once.

## Using it

- Drag to move, pinch to zoom, tap a creature, then **Inspect** (body, brain, lineage, genome).
- ⤨ follows a random creature. The speed menu goes up to **Max**.
- Chart button: population, diversity, behaviour, species, mutation outcomes.
- Flask: new worlds, settings, save and load.

Evolution is slow to watch at 1×. Use Max for a while, then slow down and look.

## What to expect

Version 2 runs much slower than version 1, and version 1 save files cannot be loaded.

Locomotion usually improves within the first simulated hour, and different seeds end up as
hoppers, swimmers, grazers or meat eaters. Flight is physically possible here but **has not
evolved** in testing.

## Build and experiment

```
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
./build/ievo_run --seed 3 --minutes 60 --every 300 --threads 4
```

## Documents

[Research](docs/RESEARCH.md) · [Architecture](docs/ARCHITECTURE.md) ·
[Evolution](docs/EVOLUTION_DESIGN.md) · [Physics](docs/PHYSICS_DESIGN.md) ·
[Decisions](docs/TECHNICAL_DECISIONS.md) · [Roadmap](docs/ROADMAP.md)
