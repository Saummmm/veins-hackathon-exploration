//
// BrakeBSM — extends Veins DemoSafetyMessage with:
//   * J2735 BSM Part I  BrakeSystemStatus
//   * J2735 BSM Part II VehicleSafetyExtensions / DE_VehicleEventFlags
//
// The EEBL flag (eventHardBraking) is the trigger for the SAE J2945/1
// Emergency Electronic Brake Light safety application. It is asserted
// when longitudinal deceleration exceeds the J2945/1 threshold of
// 0.4 g (≈ −3.92 m/s²) — distinct from, and harder than, the routine
// brake-applied condition.
//

import veins.modules.messages.DemoSafetyMessage;

namespace brake_attack;

packet BrakeBSM extends veins::DemoSafetyMessage {
    // ---- J2735 BSM Part I — BrakeSystemStatus ----
    uint8_t wheelBrakes      = 0;   // bit0=unavail, bits1-4 = wheels (0x0F = all)
    uint8_t tractionControl  = 0;
    uint8_t absStatus        = 0;
    uint8_t scsStatus        = 0;
    uint8_t brakeBoost       = 0;
    uint8_t auxBrakes        = 0;

    // ---- J2735 BSM Part II — VehicleSafetyExtensions / events bits ----
    // Only the three we exercise here; full bitstring has ~13 flags in spec.
    bool eventHardBraking       = false;   // EEBL trigger (J2945/1)
    bool eventABSactivated      = false;
    bool eventStabilityControl  = false;

    // ---- Ground truth (oracle; not in real BSM) ----
    bool gtIsBraking      = false;   // true deceleration < brakeAccelThreshold
    bool gtIsHardBraking  = false;   // true deceleration < eeblAccelThreshold
    bool gtIsAttacker     = false;
    int  gtAttackType     = 0;       // 0 honest; 32-37 brake-attack family
}
