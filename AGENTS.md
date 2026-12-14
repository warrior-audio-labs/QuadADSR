# Quad ADSR — project notes

Accessible four-envelope ADSR module with CV control on every stage,
Warrior Audio Labs, slug `QuadADSR`. Design contract:
`QuadADSR_Design_Spec.md`; frozen controls: `QuadADSR_Control_Spec.md`;
build phases: `QuadADSR_Implementation_Plan.md`; owner ear tests:
`QuadADSR_Acceptance_Checklist.md`.

Suite rules in the workspace root AGENTS.md apply in full (RackAccess
first, standard widgets only, creation order = panel order, real-unit
spoken values, append-only enums, manifest ABI-major packaging gate,
completion sweeps before done).

Key decisions (2026-12-14): four fully independent ADSRs (own gate + out
each, no shared/master gate); per-stage CV jack + attenuverter on all
16 stages (log-domain times, linear sustain, clamped); exponential
one-pole segments (coeff 1−exp(−4/(T·sr))), retrigger-from-current;
per-envelope Loop switch; grid panel (envelopes as rows, stages as
columns, 630×380 px); no factory presets (params-only portable state);
no MIDI, no lights.

## Mandatory build completion cycle
After every build of this module, without exception: complete bug sweep of the whole build and fix every issue found; behaviour-preserving code cleanup (tidy code, re-verify by rebuilding so the build is not broken); complete accessibility/stability/reliability sweep; then safe refinements checked to introduce no new bugs. Only when all sweeps pass: confirm the `plugin.json` MAJOR version matches the Rack ABI major, publish to GitHub, clean-install hash-verified into `~/Library/Application Support/Rack2/plugins-mac-arm64/<Slug>/`, and copy the plain-named package to `/Users/studiomac/Desktop/test builds/mac/vcv rack plugins/<Project>/` and `/Users/studiomac/Desktop/vcv rack live machine/vcv plugins/warrior audio labs/<Plugin>/`. Full rule: suite AGENTS.md `## Mandatory per-build completion cycle`. Never mark the build complete or publish before the sweeps pass; if any step cannot be completed, say so plainly in the report.
