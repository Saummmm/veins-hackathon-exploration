//
// BrakeApp.h
//
// One DSRC application that covers role + reaction model via params:
//
//   reactionMode:
//     "none"      — beacon + log only (passive observer)
//     "general"   — credulous follower; reacts to any Part I brake claim
//                   (single-beacon trust, immediate slowdown). Worst-case
//                   upper bound on attack impact.
//     "eebl"      — credulous EEBL-trusting follower; reacts to the Part II
//                   eventHardBraking flag with the same single-beacon-trust
//                   model. Also upper-bound.
//     "eebl_spec" — J2945/1-aligned EEBL: the flag triggers a *driver alert*,
//                   not autonomous braking. A uniform driver reaction delay
//                   elapses, then (if the alert is still plausible) a
//                   slowdown is applied. Closer to spec.
//
// The "credulous" and "spec" modes together bracket the realistic range
// of receiver behaviour — upper bound vs. nominal.
//
//   attackType:
//      0  HONEST                  no falsification
//      32 BRAKE_CONSTANT_TRUE     wheelBrakes always set
//      33 BRAKE_CONSTANT_FALSE    wheelBrakes always clear
//      34 BRAKE_RANDOM            wheelBrakes random per beacon
//      35 BRAKE_FLIP              wheelBrakes = ! ground truth
//      36 EEBL_PHANTOM            eventHardBraking always asserted
//      37 EEBL_SUPPRESS           eventHardBraking always cleared
//

#pragma once

#include <fstream>
#include <unordered_map>
#include "veins/modules/application/ieee80211p/DemoBaseApplLayer.h"
#include "veins/modules/messages/BrakeBSM_m.h"

namespace brake_attack {

class BrakeApp : public veins::DemoBaseApplLayer {
public:
    enum AttackType {
        HONEST               = 0,
        BRAKE_CONSTANT_TRUE  = 32,
        BRAKE_CONSTANT_FALSE = 33,
        BRAKE_RANDOM         = 34,
        BRAKE_FLIP           = 35,
        EEBL_PHANTOM         = 36,
        EEBL_SUPPRESS        = 37,
    };

    enum ReactionMode {
        REACT_NONE      = 0,
        REACT_GENERAL   = 1,
        REACT_EEBL      = 2,
        REACT_EEBL_SPEC = 3,
    };

    void initialize(int stage) override;
    void finish() override;

protected:
    void onBSM(veins::DemoSafetyMessage* bsm) override;
    void handleSelfMsg(cMessage* msg) override;
    void handlePositionUpdate(cObject* obj) override;
    void populateWSM(veins::BaseFrame1609_4* wsm,
                     veins::LAddress::L2Type rcvId = veins::LAddress::L2BROADCAST(),
                     int serial = 0) override;

private:
    // --- role ---
    bool isAttacker = false;
    int  attackType = HONEST;

    // --- mode + params ---
    ReactionMode reactionMode      = REACT_NONE;
    double attackerPercent         = 30.0;
    double brakeAccelThreshold     = -0.5;     // m/s², Part I trigger
    double eeblAccelThreshold      = -3.92;    // m/s², J2945/1 (0.4 g)

    double reactRangeGeneral       = 80.0;     // m forward
    double reactRangeEEBL          = 150.0;    // m forward
    double reactCooldown           = 1.5;      // s between reactions

    double slowdownFactorGeneral   = 0.7;      // credulous Part I
    double slowdownFactorEEBL      = 0.4;      // credulous EEBL (panic)
    double slowdownFactorEEBLSpec  = 0.6;      // spec EEBL (startled driver)
    double slowdownDuration        = 2.0;      // s for TraCI slowDown

    // J2945/1-aligned driver reaction delay (uniform, seconds)
    double driverDelayMin          = 1.2;
    double driverDelayMax          = 1.8;

    // --- ground-truth estimator ---
    double lastSpeed    = 0.0;
    double lastTime     = 0.0;
    double currentAccel = 0.0;

    // --- reaction state ---
    double lastReactionTime = -1e9;

    // Pending-alert table for EEBL spec mode. Key = the timer self-message
    // we scheduled; value = trigger info needed at firing time.
    struct PendingAlert {
        int triggerSnd;
        bool   triggerWasAttacker;
        int    triggerAttackType;
        veins::Coord triggerSndPos;
        double alertTime;
    };
    std::unordered_map<cMessage*, PendingAlert> pendingAlerts;

    // --- shared logs ---
    static std::ofstream sBeaconLog;
    static std::ofstream sReactionLog;
    static std::ofstream sAlertLog;
    static bool          sHeadersWritten;

    // --- helpers ---
    bool   computeBrakeState();
    int    assignRole();
    bool   senderIsAhead(const veins::Coord& sndPos, double& outDistance) const;
    void   reactCredulous(BrakeBSM* bsm, bool triggeredByEEBL);
    void   raiseEEBLSpecAlert(BrakeBSM* bsm);
    void   fireDelayedSlowdown(cMessage* timer);
    void   logBeacon(BrakeBSM* bsm);
    void   logReaction(int trigSnd, bool trigAttacker,
                       int trigType, bool eebl, bool wasSpecMode,
                       double targetSpeed, double currentSpeed,
                       double distance, double delaySec);
    void   logAlert(int trigSnd, bool trigAttacker,
                    int trigType, double delaySec);
};

} // namespace brake_attack
