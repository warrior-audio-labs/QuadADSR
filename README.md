# Quad ADSR

This is the Quad ADSR by Warrior Audio Labs. The Quad ADSR is a Quad ADSR module for VCV rack. Every stage is CV controllable. I built this module because I did not want to have to keep inserting ADSRs into my patch. Each envelope has its own gate input and output, and a Loop switch that cycles it for as long as its gate is held. It is 100% compatible with rack access. And should be 100% usable by blind users using screen readers. It was vibe coded with AI, Opencode specifically. I am not a software developer and I do not claim to be one. If you are a user, feel free to enjoy this plugin and report any errors or bugs that you encounter. And if you are a developer and feel that you can improve this plugin in a meaningful way, then feel free to submit your contributions.

An accessible four-envelope ADSR module for VCV Rack, built
RackAccess-first with a grid panel: envelopes as rows, stages as columns.
Each of the four independent ADSRs has its own gate input and 0–10 V CV
output, exponential one-pole stage curves, retrigger-from-current
behaviour, and a Loop switch that cycles the envelope while its gate is
held. Every stage (Attack, Decay, Sustain, Release) of every envelope
has its own CV input with an attenuverter knob, so the full envelope
shape can be performed by modulation.

## Using Quad ADSR with VoiceOver and RackAccess

Tab order walks the grid row by row. Per envelope: **Envelope N Gate
Input**, **Envelope N Loop** switch, then for each stage — **Attack**,
**Decay**, **Sustain**, **Release** — the stage knob, its **CV Input**
jack, and its **CV Amount** attenuverter (−100…+100%), finishing with
**Envelope N Output**.

- Stage times are log-mapped knobs (1 ms–10 s) spoken in ms/s; Sustain
  speaks percent. Stage CVs sum in the normalised domain (±5 V at full
  attenuator sweeps the stage’s whole range, clamped), so a sequencer or
  LFO can perform the envelope shape itself while the knobs set the base
  values. Unpatched CV jacks leave knob values untouched.
- A gate rise (re)triggers Attack from the current level; gate fall in
  any stage moves to Release. With **Loop** on, reaching Sustain while
  the gate is held immediately re-enters Attack, cycling for as long as
  the gate stays up.
- No factory presets ship: the panel defaults (Attack 10 ms, Decay
  200 ms, Sustain 70%, Release 300 ms, attenuverters +100%, Loop off)
  are the starting point, and Rack patch/preset saving carries every
  setting between machines unchanged.

## Controls reference (per envelope, ×4)

| Control | Range | Default | Spoken value |
|---|---|---|---|
| Attack / Decay / Release | 1 ms–10 s (log) | 10 ms / 200 ms / 300 ms | ms/s, effective with CV |
| Sustain | 0–100% | 70% | percent, effective with CV |
| Stage CV Amounts (A/D/S/R) | −100…+100% | +100% | signed percent |
| Loop | Off / On | Off | On/Off |

## Ports

Per envelope (×4): Gate Input; Attack CV, Decay CV, Sustain CV, Release
CV Inputs; Output (0–10 V). No audio inputs or outputs, no lights.

## Building from source

Requirements: [VCV Rack](https://vcvrack.com/) 2.x and the
[Rack SDK](https://vcvrack.com/downloads/) for your platform, plus GNU Make and a
C++11 compiler. This plugin has no extra dependencies.

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin.dylib / plugin.dll / plugin.so
make dist       # create dist/QuadADSR-<version>-<os>-<cpu>.vcvplugin
make install    # build and install into your Rack user plugins folder
```

On Windows, build inside MSYS2 (mingw64 shell) with the Windows Rack SDK.
GitHub Actions builds all four packages (macOS x64 and ARM64, Windows x64,
Linux x64) on every push; pushing a tag such as `v2.0.0` publishes them as a
GitHub Release (the tag must match the version in `plugin.json` — the MAJOR
version must match the Rack ABI major, currently 2).

## Installation

Manual install: unzip the `.vcvplugin` package into Rack’s user plugins folder
(`Documents/Rack2/plugins-mac-arm64/` on macOS ARM64, `plugins-win-x64/` on
Windows, `plugins-lin-x64/` on Linux), then restart Rack. Or use `make install`
when building from source.

## Licence

Quad ADSR is free software under the **GNU General Public License v3.0 or
later** (see the `LICENSE` file). Original implementation; no third-party code
or content is included.
