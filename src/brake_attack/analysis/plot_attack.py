#!/usr/bin/env python3
"""
plot_attack.py — Generates figures for the OmniAir submission.

Per-run mode (single config):
    python plot_attack.py per-run \\
        --beacons   results/eebl_spec_beacons.csv \\
        --reactions results/eebl_spec_reactions.csv \\
        --alerts    results/eebl_spec_alerts.csv \\
        --label EEBLSpec

Comparison mode (credulous vs spec):
    python plot_attack.py compare \\
        --cred-reactions results/eebl_cred_reactions.csv \\
        --spec-reactions results/eebl_spec_reactions.csv \\
        --spec-alerts    results/eebl_spec_alerts.csv \\
        --out fig_compare.pdf
"""

import argparse
import sys
from pathlib import Path

import pandas as pd
import matplotlib.pyplot as plt


# ----------------------------------------------------------------------------
# loaders
# ----------------------------------------------------------------------------
def load_beacons(path):
    df = pd.read_csv(path)
    df["claimedBrake"]     = (df["claimedBrakes"].astype(int) != 0).astype(int)
    df["claimedHardBrake"] = df["claimedHardBrake"].astype(int)
    df["gtBrake"]          = df["gtBrakes"].astype(int)
    df["gtHardBrake"]      = df["gtHardBrake"].astype(int)
    df["isAttacker"]       = df["sndIsAttacker"].astype(int)
    df["t_bin"]            = df["time"].astype(float).round(0)
    return df


def load_reactions(path):
    p = Path(path)
    if not p.exists():
        return None
    df = pd.read_csv(p)
    if df.empty:
        return None
    df["triggerWasAttacker"] = df["triggerWasAttacker"].astype(int)
    df["triggerWasEEBL"]     = df["triggerWasEEBL"].astype(int)
    df["specMode"]           = df["specMode"].astype(int)
    df["t_bin"]              = df["time"].astype(float).round(0)
    df["phantom"]            = df["triggerWasAttacker"]
    return df


def load_alerts(path):
    p = Path(path)
    if not p.exists():
        return None
    df = pd.read_csv(p)
    if df.empty:
        return None
    df["triggerWasAttacker"] = df["triggerWasAttacker"].astype(int)
    df["t_bin"]              = df["time"].astype(float).round(0)
    df["phantom"]            = df["triggerWasAttacker"]
    return df


# ----------------------------------------------------------------------------
# per-run figures
# ----------------------------------------------------------------------------
def fig_claims(df, out, label):
    fig, ax = plt.subplots(figsize=(8, 4))
    g = df.groupby(["t_bin", "isAttacker"])["claimedBrake"].mean().unstack(fill_value=0)
    if 0 in g.columns:
        ax.plot(g.index, g[0], label="Honest senders (claimed)")
    if 1 in g.columns:
        ax.plot(g.index, g[1], label="Attacker senders (claimed)", linestyle="--")
    gt = df.groupby("t_bin")["gtBrake"].mean()
    ax.plot(gt.index, gt, label="Ground-truth braking", alpha=0.6)
    ax.set_xlabel("Time (s)"); ax.set_ylabel("Fraction claiming braking")
    ax.set_ylim(-0.05, 1.05)
    ax.set_title(f"[{label}] Claimed vs actual brake state")
    ax.legend(fontsize=9); ax.grid(alpha=0.3); fig.tight_layout()
    fig.savefig(out, bbox_inches="tight"); print(f"  wrote {out}")


def fig_impact(beacons, reactions, out, label):
    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(8, 6), sharex=True)
    if reactions is None or reactions.empty:
        ax1.text(0.5, 0.5, "No reactions logged", ha="center", va="center",
                 transform=ax1.transAxes); ax1.axis("off")
    else:
        g = reactions.groupby(["t_bin", "phantom"]).size().unstack(fill_value=0)
        if 1 in g.columns:
            ax1.plot(g.index, g[1], label="Phantom (attacker-caused)",
                     linewidth=1.8, color="C3")
        if 0 in g.columns:
            ax1.plot(g.index, g[0], label="Legitimate", linewidth=1.2,
                     color="C0", alpha=0.7)
        ax1.set_ylabel("Reactions / s")
        ax1.set_title(f"[{label}] Reactive slowdowns over time")
        ax1.legend(fontsize=9); ax1.grid(alpha=0.3)

    honest = beacons[beacons["isAttacker"] == 0].copy()
    g = honest.groupby(["t_bin", "sndId"])["sndSpeed"].mean().reset_index()
    avg = g.groupby("t_bin")["sndSpeed"].mean()
    p10 = g.groupby("t_bin")["sndSpeed"].quantile(0.10)
    p90 = g.groupby("t_bin")["sndSpeed"].quantile(0.90)
    ax2.plot(avg.index, avg.values, label="Mean honest-vehicle speed",
             color="C2")
    ax2.fill_between(avg.index, p10.values, p90.values,
                     alpha=0.2, color="C2", label="10-90 % envelope")
    ax2.set_xlabel("Time (s)"); ax2.set_ylabel("Speed (m/s)")
    ax2.legend(fontsize=9); ax2.grid(alpha=0.3); fig.tight_layout()
    fig.savefig(out, bbox_inches="tight"); print(f"  wrote {out}")


def fig_funnel(alerts, reactions, out, label):
    """Alert -> action funnel: how many spec-mode alerts became slowdowns?"""
    fig, ax = plt.subplots(figsize=(7, 4))
    if alerts is None or alerts.empty:
        ax.text(0.5, 0.5, "No alerts (not eebl_spec mode?)",
                ha="center", va="center", transform=ax.transAxes)
        ax.axis("off"); fig.tight_layout()
        fig.savefig(out, bbox_inches="tight"); print(f"  wrote {out}")
        return

    spec_r = (reactions[reactions["specMode"] == 1]
              if reactions is not None and not reactions.empty
              else pd.DataFrame(columns=["phantom"]))

    a_phantom = (alerts.phantom == 1).sum()
    a_real    = (alerts.phantom == 0).sum()
    r_phantom = (spec_r.phantom == 1).sum() if not spec_r.empty else 0
    r_real    = (spec_r.phantom == 0).sum() if not spec_r.empty else 0

    cats   = ["Alerts raised", "Slowdowns executed"]
    width  = 0.35
    x      = [0, 1]
    ax.bar([i - width/2 for i in x], [a_phantom, r_phantom], width,
           label="Phantom (attacker)", color="C3")
    ax.bar([i + width/2 for i in x], [a_real, r_real], width,
           label="Legitimate", color="C0")
    ax.set_xticks(x); ax.set_xticklabels(cats)
    ax.set_ylabel("Event count")
    ax.set_title(f"[{label}] J2945/1 alert → action funnel")
    ax.legend(fontsize=9); ax.grid(alpha=0.3, axis="y")
    fig.tight_layout(); fig.savefig(out, bbox_inches="tight"); print(f"  wrote {out}")


def print_summary(beacons, reactions, alerts, label):
    print(f"\n=== [{label}] summary ===")
    n_atk = beacons[beacons.isAttacker==1]['sndId'].nunique()
    n_hon = beacons[beacons.isAttacker==0]['sndId'].nunique()
    print(f"  beacons received       : {len(beacons):,}")
    print(f"  distinct attackers     : {n_atk}")
    print(f"  distinct honest        : {n_hon}")
    if reactions is not None and not reactions.empty:
        total = len(reactions)
        phan  = (reactions.phantom == 1).sum()
        print(f"  reactions total        : {total:,}")
        print(f"  phantom (attacker)     : {phan:,}  ({100*phan/max(total,1):.1f} %)")
    if alerts is not None and not alerts.empty:
        total = len(alerts)
        phan  = (alerts.phantom == 1).sum()
        print(f"  alerts total           : {total:,}")
        print(f"  alerts phantom         : {phan:,}  ({100*phan/max(total,1):.1f} %)")
        if reactions is not None and not reactions.empty:
            spec_r = reactions[reactions.specMode == 1]
            if not spec_r.empty:
                ratio = len(spec_r) / total
                print(f"  alert->slowdown ratio  : {ratio*100:.1f} %  "
                      "(rest were dismissed by plausibility recheck)")


# ----------------------------------------------------------------------------
# comparison figure: credulous vs spec
# ----------------------------------------------------------------------------
def fig_compare(cred_r, spec_r, spec_a, out):
    """The money figure for the paper: upper-bound vs nominal impact."""
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12, 4.5))

    # Left: phantom-reaction rate per second, both models overlaid
    if cred_r is not None and not cred_r.empty:
        g = cred_r[cred_r.phantom == 1].groupby("t_bin").size()
        ax1.plot(g.index, g.values, label="Credulous (upper bound)",
                 linewidth=1.8, color="C3")
    if spec_r is not None and not spec_r.empty:
        g = spec_r[spec_r.phantom == 1].groupby("t_bin").size()
        ax1.plot(g.index, g.values, label="J2945/1 spec (nominal)",
                 linewidth=1.8, color="C1")
    ax1.set_xlabel("Time (s)")
    ax1.set_ylabel("Phantom slowdowns / s")
    ax1.set_title("Phantom-brake impact: receiver-model sensitivity")
    ax1.legend(fontsize=10); ax1.grid(alpha=0.3)

    # Right: total counts side by side, including dismissed alerts
    labels  = ["Credulous\nreactions", "Spec alerts", "Spec slowdowns"]
    cred_p  = (cred_r.phantom == 1).sum() if cred_r is not None else 0
    cred_r_ = (cred_r.phantom == 0).sum() if cred_r is not None else 0
    alt_p   = (spec_a.phantom == 1).sum() if spec_a is not None else 0
    alt_r   = (spec_a.phantom == 0).sum() if spec_a is not None else 0
    spc_p   = (spec_r.phantom == 1).sum() if spec_r is not None else 0
    spc_r_  = (spec_r.phantom == 0).sum() if spec_r is not None else 0

    width = 0.4
    x = range(len(labels))
    ax2.bar([i - width/2 for i in x], [cred_p, alt_p, spc_p], width,
            label="Phantom (attacker-caused)", color="C3")
    ax2.bar([i + width/2 for i in x], [cred_r_, alt_r, spc_r_], width,
            label="Legitimate", color="C0")
    ax2.set_xticks(list(x)); ax2.set_xticklabels(labels, fontsize=9)
    ax2.set_ylabel("Event count")
    ax2.set_title("Attack impact across receiver models")
    ax2.legend(fontsize=9); ax2.grid(alpha=0.3, axis="y")

    fig.tight_layout(); fig.savefig(out, bbox_inches="tight")
    print(f"wrote {out}")

    if cred_p and spc_p:
        ratio = spc_p / cred_p
        print(f"\nKey number for the paper:")
        print(f"  Spec model retains {ratio*100:.1f} % of credulous-model phantom impact")
        print(f"  ({spc_p} phantom slowdowns under J2945/1 spec vs "
              f"{cred_p} under credulous upper bound)")


# ----------------------------------------------------------------------------
# main
# ----------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)

    p1 = sub.add_parser("per-run")
    p1.add_argument("--beacons",   required=True, type=Path)
    p1.add_argument("--reactions", required=True, type=Path)
    p1.add_argument("--alerts",    required=True, type=Path)
    p1.add_argument("--label",     default="run")
    p1.add_argument("--outdir",    default=Path("."), type=Path)

    p2 = sub.add_parser("compare")
    p2.add_argument("--cred-reactions", required=True, type=Path)
    p2.add_argument("--spec-reactions", required=True, type=Path)
    p2.add_argument("--spec-alerts",    required=True, type=Path)
    p2.add_argument("--out", default=Path("fig_compare.pdf"), type=Path)

    args = ap.parse_args()

    if args.cmd == "per-run":
        if not args.beacons.exists():
            print(f"error: {args.beacons} not found", file=sys.stderr); return 1
        args.outdir.mkdir(parents=True, exist_ok=True)
        b = load_beacons(args.beacons)
        r = load_reactions(args.reactions)
        a = load_alerts(args.alerts)
        fig_claims (b,    args.outdir / f"fig1_claims_{args.label}.pdf",   args.label)
        fig_impact (b, r, args.outdir / f"fig2_impact_{args.label}.pdf",   args.label)
        fig_funnel (a, r, args.outdir / f"fig3_funnel_{args.label}.pdf",   args.label)
        print_summary(b, r, a, args.label)
        return 0

    if args.cmd == "compare":
        cred_r = load_reactions(args.cred_reactions)
        spec_r = load_reactions(args.spec_reactions)
        spec_a = load_alerts   (args.spec_alerts)
        fig_compare(cred_r, spec_r, spec_a, args.out)
        return 0


if __name__ == "__main__":
    sys.exit(main())
