# Brake-Status & EEBL Attack on Veins BSMs

A Veins extension that injects falsified J2735 brake fields and measures
phantom-braking impact under **two defensible receiver models**:

- **Credulous** — single-beacon trust, immediate slowdown. **Worst-case
  upper bound** on what the attack can do.
- **J2945/1-aligned EEBL spec** — driver alert + uniform reaction delay
  + plausibility recheck before any slowdown. **Nominal estimate.**

Together they **bracket the realistic impact range**. That bracketing
*is* the contribution — instead of arguing about which receiver model
is "correct," you show that the attack works across the range, with
quantitative numbers for each end.

Targets **Veins 5.x** (4.7.1 patch notes at the bottom).

---

## Why two models

V2X is not a settled engineering domain. Different OEMs implement
EEBL receivers differently. Some treat the flag as a driver alert
(per J2945/1). Some experimental CACC stacks use it as a control
input. Picking one model and defending it as "what cars do" invites
endless argument.

Instead we report two numbers per attack:

> *"Under a credulous receiver, attacker beacons cause N phantom
> slowdowns. Under a J2945/1-aligned receiver with 1.2-1.8s driver
> delay and plausibility recheck, attacker beacons cause M phantom
> slowdowns. The attack works across the range; the gap quantifies
> how much receiver-side sanity-checking helps."*

That framing is hard to argue with. Reviewers can plug in their own
receiver and re-run; that's a feature, not a bug.

---

## File layout

```
brake_attack/
├── messages/BrakeBSM.msg
├── apps/
│   ├── BrakeApp.h
│   ├── BrakeApp.cc
│   └── BrakeApp.ned
├── simulations/omnetpp.ini.snippet
└── analysis/plot_attack.py
```

## Reaction models

| Mode         | Trust   | Trigger field        | Delay         | Action                          |
|--------------|---------|----------------------|---------------|---------------------------------|
| `none`       | —       | —                    | —             | Log only                        |
| `general`    | Single  | wheelBrakes != 0     | None          | slowDown(0.7×v, 2s)             |
| `eebl`       | Single  | eventHardBraking     | None          | slowDown(0.4×v, 2s)             |
| `eebl_spec`  | Single  | eventHardBraking     | U(1.2-1.8s)  | Recheck forward zone, slowDown(0.6×v, 2s) |

The `eebl_spec` model does an explicit plausibility recheck at firing
time: if the original sender is no longer in the forward zone, the
alert is dismissed without action — modelling a human driver who no
longer perceives a threat.

## Build & run

```bash
cp -r brake_attack ~/src/veins/src/
cd ~/src/veins && make makefiles && make MODE=release -j$(nproc)
```

Paste `simulations/omnetpp.ini.snippet` into your example's
`omnetpp.ini`. Then run the bracketing pair:

```bash
cd ~/src/veins/examples/veins
./run -u Cmdenv -c EEBL_Credulous     # upper bound
./run -u Cmdenv -c EEBL_Spec          # nominal (spec-aligned)
```

## Figures

```bash
cd analysis && pip install pandas matplotlib

# Per-run figures for each config:
python plot_attack.py per-run \
    --beacons   ../examples/veins/results/eebl_spec_beacons.csv \
    --reactions ../examples/veins/results/eebl_spec_reactions.csv \
    --alerts    ../examples/veins/results/eebl_spec_alerts.csv \
    --label     EEBLSpec

# The comparison figure (the money slide):
python plot_attack.py compare \
    --cred-reactions ../examples/veins/results/eebl_cred_reactions.csv \
    --spec-reactions ../examples/veins/results/eebl_spec_reactions.csv \
    --spec-alerts    ../examples/veins/results/eebl_spec_alerts.csv \
    --out            fig_compare.pdf
```

The compare command prints the headline number:

```
Key number for the paper:
  Spec model retains XX.X % of credulous-model phantom impact
```

That's your one-line result.

---

## OmniAir story arc

1. **Baseline_EEBLSpec** — no attackers, spec-aligned receivers. Show
   that the system behaves normally with the receiver model we use
   throughout. Sanity.
2. **EEBL_Credulous** — 30 % EEBL phantom attackers, credulous
   receivers. *Per-run figures*. Headline: "X phantom slowdowns per
   minute, Y% of all reactor slowdowns are attacker-caused."
3. **EEBL_Spec** — same attack, J2945/1-aligned receivers with driver
   delay + plausibility recheck. *Per-run figures*. Headline: "Still
   X′ phantom slowdowns. Spec recheck dismisses Z% of alerts but the
   attack still gets through."
4. **Compare** — side-by-side. *This is the money slide.* The
   bracketing quantifies how much the J2945/1 receiver-side sanity
   checks help, and how much they don't.
5. **FlipBypass** — bonus: show a naive plausibility detector that
   catches constant-true, then show the flip attack evading it. Sets
   up future-work direction.

---

## Honest limitations

This block goes in the paper:

- **Receiver behaviour is implementation-defined.** We model two
  endpoints (credulous, J2945/1-spec). Real ADAS varies; our results
  bracket but do not characterise any specific product.
- **TraCI `slowDown()` is a kinematic stand-in** for a real brake
  actuator. Faithful enough for cascade-level metrics, insufficient
  for crash-physics claims.
- **No sensor fusion.** Real EEBL receivers can cross-check against
  radar/lidar/camera, which would dampen impact further. Adding a
  basic `getLeader()` cross-check is ~ 15 lines and would extend the
  bracket downward.
- **One mobility scenario, one set of driver-delay bounds.** Sweeping
  the delay range and across maps is straightforward future work.
- **No IEEE 1609.2 / SCMS modelling.** The attacker is assumed to be a
  credentialed insider — the standard threat model in misbehaviour
  research.

---

## Attack code reference

| Code | Name                | Field falsified            |
|------|---------------------|----------------------------|
| 32   | BRAKE_CONSTANT_TRUE  | wheelBrakes always 0x0F   |
| 33   | BRAKE_CONSTANT_FALSE | wheelBrakes always 0      |
| 34   | BRAKE_RANDOM         | wheelBrakes random        |
| 35   | BRAKE_FLIP           | wheelBrakes = ! truth     |
| 36   | EEBL_PHANTOM         | eventHardBraking = true   |
| 37   | EEBL_SUPPRESS        | eventHardBraking = false  |

Codes 0–31 reserved for VeReMi position/speed attacks (label space
disjoint by design).

---

## Veins 4.7.1 patches

1. `BrakeApp.h` — `DemoBaseApplLayer` → `BaseWaveApplLayer`. Include
   becomes `veins/modules/application/ieee80211p/BaseWaveApplLayer.h`.
2. `BrakeBSM.msg` — `extends veins::DemoSafetyMessage` →
   `extends WaveShortMessage`. Import `veins.modules.messages.WaveShortMessage`.
3. `BrakeApp.cc` — in `senderIsAhead()`, replace
   `mobility->getHeading().getRad()` with `mobility->getAngleRad()`.

Everything else is identical.
