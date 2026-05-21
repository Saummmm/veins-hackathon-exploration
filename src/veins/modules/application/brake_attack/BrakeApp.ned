//
// BrakeApp.ned
//

package org.car2x.veins.modules.application.brake_attack;

import org.car2x.veins.modules.application.ieee80211p.DemoBaseApplLayer;

simple BrakeApp extends DemoBaseApplLayer
{
    parameters:
        @class(brake_attack::BrakeApp);
        @display("i=block/app2");

        // ---- attacker assignment ----
        double attackerPercent = default(30.0);

        // ---- ground-truth thresholds ----
        double brakeAccelThreshold = default(-0.5);    // Part I (m/s^2)
        double eeblAccelThreshold  = default(-3.92);   // J2945/1 (0.4 g)

        // ---- attack ----
        int attackType = default(32);

        // ---- reaction model ----
        // "none"      — log only
        // "general"   — credulous: react immediately to any Part I claim
        // "eebl"      — credulous: react immediately to eventHardBraking
        // "eebl_spec" — J2945/1 alert + driver delay + plausibility recheck
        string reactionMode = default("none");

        // J2945/1-aligned driver reaction delay (uniform, seconds)
        double driverDelayMin = default(1.2);
        double driverDelayMax = default(1.8);

        // ---- logs ----
        string beaconLog   = default("results/beacons.csv");
        string reactionLog = default("results/reactions.csv");
        string alertLog    = default("results/alerts.csv");
}
