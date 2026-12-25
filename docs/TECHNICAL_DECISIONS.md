# Technical decisions

| Decision | Alternatives | Why |
|---|---|---|
| C++17 core, C interface | Pure Swift; Rust | Developed and experimented on Linux, runs unchanged on iOS; no bridging runtime. Cost: two languages |
| Own physics | SpriteKit, SceneKit, Box2D, MuJoCo | Needs determinism, torque-limited muscles, fluid forces and thread-per-creature stepping |
| 2.5D | 3D rigid bodies | Affordable population sizes; see PHYSICS_DESIGN.md |
| XPBD with substeps | Impulse solver, reduced coordinates | Stable for arbitrary mutated bodies |
| Metal instanced capsules | SpriteKit, SwiftUI Canvas | Thousands of primitives at low CPU cost |
| SwiftUI + Observation, iOS 17 | UIKit | Less code; Swift Charts built in |
| XcodeGen (`project.yml`) | Committed `.xcodeproj` | Editable from Windows, no merge noise |
| Unsigned IPA from CI | Signing in CI | A free Apple ID cannot sign in CI cleanly; sideloading tools re-sign on your PC |
| Creature-level parallelism | GPU compute | Simple, deterministic; GPUs suit uniform bodies better |
| Custom binary saves | Codable / JSON | Exact float state, small, fast. Versioned, not forward compatible |

## Performance

Version 2 is much heavier: about 10-12x real time per core with 100-400 creatures on the build
machine. The figure below is for version 1. Version 2 has not been measured on an iPhone.

On a 2-core x86-64 build machine, a 160-creature world runs at roughly 70× real time or better.
**Not measured on an iPhone**; the status bar shows the achieved speed.

## Signing and sideloading

iOS runs only signed apps, and a simulator build will not install on a phone. CI builds for
`iphoneos` with signing disabled and zips `Payload/iEvo.app`. Sideloadly or AltStore then signs it
with your Apple ID. With a free account the app expires after 7 days (re-install to renew; data
stays if you do not delete the app), and at most 3 sideloaded apps can be active. A paid developer
account extends this to a year.

GitHub-hosted standard runners, including macOS, are free for public repositories.
