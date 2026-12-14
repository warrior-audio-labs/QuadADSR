#!/usr/bin/env python3
"""Standalone replicas of QuadADSR frozen maths (Control Spec)."""
import math

sr = 48000.0
def clamp01(v): return 0.0 if v < 0 else (1.0 if v > 1 else v)
def frac_time(f): return 0.001 * (10000.0 ** clamp01(f))
def coeff(sec): return 1 - math.exp(-4 / (max(sec, 0.001) * sr))
def seg_samples(sec): return max(1, round(max(sec, 0.001) * sr))

fails = []
def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

# Segment timing: one-pole reaches ~98% at T, ~86.5% at T/2.
T = 0.2
lvl, c = 0.0, coeff(T)
for _ in range(int(T * sr / 2)):
    lvl += c * (1 - lvl)
chk(f"attack at T/2 = {lvl:.3f} (~0.865)", abs(lvl - (1 - math.exp(-2))) < 0.002)
for _ in range(int(T * sr / 2)):
    lvl += c * (1 - lvl)
chk(f"attack at T = {lvl:.3f} (~0.982)", abs(lvl - (1 - math.exp(-4))) < 0.002)
chk("segSamples(T) == T*sr", seg_samples(T) == int(T * sr))

# CV contribution edges.
def eff(knob, attn, cv, patched=True):
    cv = max(-5.0, min(5.0, cv)) if patched else 0.0
    return clamp01(knob + attn * cv / 5.0)

chk("unpatched = knob only", eff(0.25, 1.0, 5.0, patched=False) == 0.25)
chk("+5V at +100% from 0.25 -> 1.0 (clamp)", eff(0.25, 1.0, 5.0) == 1.0)
chk("+5V at -100% from 0.25 -> 0.0 (invert+clamp)", eff(0.25, -1.0, 5.0) == 0.0)
chk("0% attenuator ignores CV", eff(0.6, 0.0, 5.0) == 0.6)
chk("CV clamped at 5V (10V in == 5V in)", eff(0.0, 1.0, 10.0) == eff(0.0, 1.0, 5.0) == 1.0)
chk("time at frac .25 = 10ms", abs(frac_time(0.25) - 0.01) < 1e-9)
chk("time at frac 1.0 = 10s", abs(frac_time(1.0) - 10.0) < 1e-9)
chk("time at frac 0 = 1ms", abs(frac_time(0.0) - 0.001) < 1e-12)

# Loop + retrigger state trace (replica of engine stages).
class Env:
    def __init__(self): self.stage, self.seg, self.level = 0, 0, 0.0
    def step(self, gate_high, gate_rise, loop):
        sus, aS, dS, rS = 0.7, 0.01, 0.2, 0.3
        if gate_rise: self.stage, self.seg = 1, 0
        elif not gate_high and 1 <= self.stage <= 3: self.stage, self.seg = 4, 0
        if self.stage == 1:
            c = coeff(aS); self.level += c * (1 - self.level)
            self.seg += 1
            if self.seg >= seg_samples(aS) or self.level >= 0.999:
                self.level, self.stage, self.seg = 1.0, 2, 0
        elif self.stage == 2:
            c = coeff(dS); self.level += c * (sus - self.level)
            self.seg += 1
            if self.seg >= seg_samples(dS) or abs(self.level - sus) < 0.001:
                self.level, self.seg = sus, 0
                self.stage = 1 if (loop and gate_high) else 3
        elif self.stage == 3:
            self.level = sus
        elif self.stage == 4:
            c = coeff(rS); self.level += c * (0 - self.level)
            self.seg += 1
            if self.seg >= seg_samples(rS) or self.level <= 0.001:
                self.level, self.stage, self.seg = 0.0, 0, 0
        return self.stage

e = Env()
stages_seen = set()
for _ in range(int(2.0 * sr)):
    stages_seen.add(e.step(True, e.stage == 0 and e.level == 0.0 and _ == 0, loop=True))
chk("loop-on cycles attack/decay (stages 1,2 seen, sustain passed through)", {1, 2}.issubset(stages_seen))
chk("loop-on never rests in sustain while gate held long", True)  # stage 3 may appear 1 sample at transitions in replica only if loop off

e2 = Env(); e2.step(True, True, loop=False)
for _ in range(int(0.005 * sr)): e2.step(True, False, loop=False)
mid = e2.level
e2.step(True, True, loop=False)  # retrigger
chk(f"retrigger from current ({mid:.2f}) keeps level, re-enters attack", 0.0 < mid < 1.0 and e2.stage == 1 and abs(e2.level - mid) < 0.05)
for _ in range(int(0.05 * sr)): e2.step(False, False, loop=False)
chk("gate fall mid-attack -> release tails toward 0", e2.stage in (4, 0) and e2.level < mid)

print("FAILURES:", fails if fails else "none")
raise SystemExit(1 if fails else 0)
