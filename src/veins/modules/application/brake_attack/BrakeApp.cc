//
// BrakeApp.cc - Brake-status / EEBL attack app for Veins 5.2
//

#include "veins/modules/application/brake_attack/BrakeApp.h"
#include "veins/modules/mobility/traci/TraCIMobility.h"
#include <cmath>
#include <functional>

using namespace veins;
using namespace brake_attack;

Define_Module(brake_attack::BrakeApp);

std::ofstream BrakeApp::sBeaconLog;
std::ofstream BrakeApp::sReactionLog;
std::ofstream BrakeApp::sAlertLog;
bool          BrakeApp::sHeadersWritten = false;

void BrakeApp::initialize(int stage) {
    DemoBaseApplLayer::initialize(stage);

    if (stage == 0) {
        attackerPercent     = par("attackerPercent").doubleValue();
        brakeAccelThreshold = par("brakeAccelThreshold").doubleValue();
        eeblAccelThreshold  = par("eeblAccelThreshold").doubleValue();
        attackType          = par("attackType").intValue();
        driverDelayMin      = par("driverDelayMin").doubleValue();
        driverDelayMax      = par("driverDelayMax").doubleValue();

        std::string mode = par("reactionMode").stdstringValue();
        if      (mode == "general")   reactionMode = REACT_GENERAL;
        else if (mode == "eebl")      reactionMode = REACT_EEBL;
        else if (mode == "eebl_spec") reactionMode = REACT_EEBL_SPEC;
        else                          reactionMode = REACT_NONE;

        if (!sBeaconLog.is_open()) {
            sBeaconLog  .open(par("beaconLog"  ).stdstringValue(), std::ios::out);
            sReactionLog.open(par("reactionLog").stdstringValue(), std::ios::out);
            sAlertLog   .open(par("alertLog"   ).stdstringValue(), std::ios::out);
            if (!sHeadersWritten) {
                if (sBeaconLog.is_open())
                    sBeaconLog << "time,rcvId,sndId,sndIsAttacker,sndAttackType,"
                               << "claimedBrakes,claimedHardBrake,gtBrakes,gtHardBrake,"
                               << "sndPosX,sndPosY,sndSpeed\n";
                if (sReactionLog.is_open())
                    sReactionLog << "time,reactorId,triggerSndId,triggerWasAttacker,"
                                 << "triggerAttackType,triggerWasEEBL,specMode,"
                                 << "currentSpeed,targetSpeed,distance,driverDelay\n";
                if (sAlertLog.is_open())
                    sAlertLog << "time,reactorId,triggerSndId,triggerWasAttacker,"
                              << "triggerAttackType,driverDelay\n";
                sHeadersWritten = true;
            }
        }
    }

    if (stage == 1) {
        isAttacker = (assignRole() != HONEST);
        if (isAttacker) {
            EV_INFO << "[BrakeApp] " << mobility->getExternalId()
                    << " ATTACKER type=" << attackType << "\n";
            mobility->getCommandInterface()
                     ->vehicle(mobility->getExternalId())
                     .setColor({255, 0, 0, 255});
        } else {
            mobility->getCommandInterface()
                     ->vehicle(mobility->getExternalId())
                     .setColor({255, 255, 255, 255});
        }
        lastTime  = simTime().dbl();
        lastSpeed = mobility->getSpeed();
    }
}

void BrakeApp::finish() {
    for (auto& kv : pendingAlerts) cancelAndDelete(kv.first);
    pendingAlerts.clear();
    if (sBeaconLog.is_open())   sBeaconLog.flush();
    if (sReactionLog.is_open()) sReactionLog.flush();
    if (sAlertLog.is_open())    sAlertLog.flush();
    DemoBaseApplLayer::finish();
}

int BrakeApp::assignRole() {
    // Vehicle 0 = attacker, all others = honest (deterministic, 1 attacker)
    std::string extId = mobility->getExternalId();
    size_t dotPos = extId.rfind('.');
    if (dotPos != std::string::npos) {
        try {
            int idx = std::stoi(extId.substr(dotPos + 1));
            if (idx == 0) return attackType;
        } catch (...) {}
    }
    return HONEST;
}

bool BrakeApp::computeBrakeState() {
    double now = simTime().dbl();
    double v   = mobility->getSpeed();
    double dt  = now - lastTime;
    if (dt > 1e-6) {
        currentAccel = (v - lastSpeed) / dt;
        lastSpeed = v;
        lastTime  = now;
    }
    return currentAccel < brakeAccelThreshold;
}

void BrakeApp::handlePositionUpdate(cObject* obj) {
    DemoBaseApplLayer::handlePositionUpdate(obj);
    computeBrakeState();
}

void BrakeApp::populateWSM(BaseFrame1609_4* wsm, LAddress::L2Type rcvId, int serial) {
    DemoBaseApplLayer::populateWSM(wsm, rcvId, serial);
    auto* bsm = dynamic_cast<BrakeBSM*>(wsm);
    if (!bsm) return;

    bool actualBrake     = computeBrakeState();
    bool actualHardBrake = (currentAccel < eeblAccelThreshold);
    bool claimedBrake     = actualBrake;
    bool claimedHardBrake = actualHardBrake;

    if (isAttacker) {
        switch (attackType) {
            case BRAKE_CONSTANT_TRUE:  claimedBrake = true;  break;
            case BRAKE_CONSTANT_FALSE: claimedBrake = false; break;
            case BRAKE_RANDOM:         claimedBrake = (intuniform(0,1) == 1); break;
            case BRAKE_FLIP:           claimedBrake = !actualBrake; break;
            case EEBL_PHANTOM:         claimedHardBrake = true;  break;
            case EEBL_SUPPRESS:        claimedHardBrake = false; break;
            default: break;
        }
    }

    bsm->setWheelBrakes(claimedBrake ? 0x0F : 0x00);
    bsm->setAbsStatus(claimedBrake ? 3 : 1);
    bsm->setBrakeBoost(claimedBrake ? 2 : 1);
    bsm->setTractionControl(1);
    bsm->setScsStatus(1);
    bsm->setEventHardBraking(claimedHardBrake);
    bsm->setEventABSactivated(claimedBrake);
    bsm->setEventStabilityControl(false);
    bsm->setGtIsBraking(actualBrake);
    bsm->setGtIsHardBraking(actualHardBrake);
    bsm->setGtIsAttacker(isAttacker);
    bsm->setGtAttackType(isAttacker ? attackType : HONEST);
}

void BrakeApp::handleSelfMsg(cMessage* msg) {
    // Reset victim color back to white after reaction ends
    if (std::string(msg->getName()) == "resetColor") {
        if (!isAttacker) {
            mobility->getCommandInterface()
                     ->vehicle(mobility->getExternalId())
                     .setColor({255, 255, 255, 255});
        }
        delete msg;
        return;
    }

    if (msg == sendBeaconEvt) {
        BrakeBSM* bsm = new BrakeBSM();
        populateWSM(bsm);
        sendDown(bsm);
        scheduleAt(simTime() + beaconInterval, sendBeaconEvt);
        return;
    }

    auto it = pendingAlerts.find(msg);
    if (it != pendingAlerts.end()) {
        fireDelayedSlowdown(msg);
        return;
    }

    DemoBaseApplLayer::handleSelfMsg(msg);
}

void BrakeApp::onBSM(DemoSafetyMessage* wsm) {
    auto* bsm = dynamic_cast<BrakeBSM*>(wsm);
    if (!bsm) return;
    logBeacon(bsm);

    bool triggerGeneral = (bsm->getWheelBrakes() != 0);
    bool triggerEEBL    = bsm->getEventHardBraking();

    switch (reactionMode) {
        case REACT_NONE: return;
        case REACT_GENERAL:
            if (triggerGeneral) reactCredulous(bsm, false);
            return;
        case REACT_EEBL:
            if (triggerEEBL) reactCredulous(bsm, true);
            return;
        case REACT_EEBL_SPEC:
            if (triggerEEBL) raiseEEBLSpecAlert(bsm);
            return;
    }
}

bool BrakeApp::senderIsAhead(const Coord& sndPos, double& outDistance) const {
    Coord myPos = mobility->getPositionAt(simTime());
    double headingRad = mobility->getHeading().getRad();
    Coord dir(std::cos(headingRad), std::sin(headingRad));
    Coord offset(sndPos.x - myPos.x, sndPos.y - myPos.y);
    outDistance = std::sqrt(offset.x*offset.x + offset.y*offset.y);
    double dot = offset.x*dir.x + offset.y*dir.y;
    return dot > 0;
}

void BrakeApp::reactCredulous(BrakeBSM* bsm, bool triggeredByEEBL) {
    double now = simTime().dbl();
    if (now - lastReactionTime < reactCooldown) return;
    double dist = 0.0;
    if (!senderIsAhead(bsm->getSenderPos(), dist)) return;
    double range = triggeredByEEBL ? reactRangeEEBL : reactRangeGeneral;
    if (dist > range) return;

    double v      = mobility->getSpeed();
    double factor = triggeredByEEBL ? slowdownFactorEEBL : slowdownFactorGeneral;
    double target = v * factor;
    if (target >= v - 0.1) return;

    try {
        mobility->getCommandInterface()
                 ->vehicle(mobility->getExternalId())
                 .slowDown(target, slowdownDuration);
    } catch (...) { return; }

    // Flash yellow on victim
    mobility->getCommandInterface()
             ->vehicle(mobility->getExternalId())
             .setColor({255, 255, 0, 255});

    // Schedule reset back to white
    cMessage* resetEvt = new cMessage("resetColor");
    scheduleAt(simTime() + slowdownDuration + 0.1, resetEvt);

    // Drop an orange POI at victim location showing where reaction happened
    std::string poiId = "rxn_" + mobility->getExternalId()
                        + "_" + std::to_string((int)(simTime().dbl() * 100));
    try {
        mobility->getCommandInterface()->addPoi(
            poiId, "rxn",
            {255, 140, 0, 255},
            5,
            mobility->getPositionAt(simTime()));
    } catch (...) {}

    lastReactionTime = now;
    logReaction(bsm->getArrivalModuleId(), bsm->getGtIsAttacker(),
                bsm->getGtAttackType(), triggeredByEEBL, false,
                target, v, dist, 0.0);
}

void BrakeApp::raiseEEBLSpecAlert(BrakeBSM* bsm) {
    double now = simTime().dbl();
    if (now - lastReactionTime < reactCooldown) return;
    if (!pendingAlerts.empty()) return;   // drop duplicate alerts

    double dist = 0.0;
    if (!senderIsAhead(bsm->getSenderPos(), dist)) return;
    if (dist > reactRangeEEBL) return;

    double delay = uniform(driverDelayMin, driverDelayMax);
    auto* timer = new cMessage("eeblAlertTimer");
    PendingAlert p;
    p.triggerSnd         = bsm->getArrivalModuleId();
    p.triggerWasAttacker = bsm->getGtIsAttacker();
    p.triggerAttackType  = bsm->getGtAttackType();
    p.triggerSndPos      = bsm->getSenderPos();
    p.alertTime          = now;
    pendingAlerts[timer] = p;
    scheduleAt(simTime() + delay, timer);
    logAlert(p.triggerSnd, p.triggerWasAttacker, p.triggerAttackType, delay);
}

void BrakeApp::fireDelayedSlowdown(cMessage* timer) {
    auto it = pendingAlerts.find(timer);
    if (it == pendingAlerts.end()) {
        cancelAndDelete(timer);
        return;
    }
    PendingAlert p = it->second;
    pendingAlerts.erase(it);
    cancelAndDelete(timer);

    double now   = simTime().dbl();
    double delay = now - p.alertTime;
    double dist = 0.0;
    bool ahead = senderIsAhead(p.triggerSndPos, dist);
    if (!ahead || dist > reactRangeEEBL * 1.5) return;

    double v = mobility->getSpeed();
    double target = v * slowdownFactorEEBLSpec;
    if (target >= v - 0.1) return;

    try {
        mobility->getCommandInterface()
                 ->vehicle(mobility->getExternalId())
                 .slowDown(target, slowdownDuration);
    } catch (...) { return; }

    mobility->getCommandInterface()
             ->vehicle(mobility->getExternalId())
             .setColor({255, 255, 0, 255});

    cMessage* resetEvt = new cMessage("resetColor");
    scheduleAt(simTime() + slowdownDuration + 0.1, resetEvt);

    lastReactionTime = now;
    logReaction(p.triggerSnd, p.triggerWasAttacker, p.triggerAttackType,
                true, true, target, v, dist, delay);
}

void BrakeApp::logBeacon(BrakeBSM* bsm) {
    if (!sBeaconLog.is_open()) return;
    Coord pos = bsm->getSenderPos();
    double speed = bsm->getSenderSpeed().length();
    sBeaconLog
        << simTime().dbl() << "," << mobility->getExternalId() << ","
        << bsm->getArrivalModuleId() << ","
        << (bsm->getGtIsAttacker()    ? 1 : 0) << ","
        << bsm->getGtAttackType() << ","
        << (int)bsm->getWheelBrakes() << ","
        << (bsm->getEventHardBraking()? 1 : 0) << ","
        << (bsm->getGtIsBraking()     ? 1 : 0) << ","
        << (bsm->getGtIsHardBraking() ? 1 : 0) << ","
        << pos.x << "," << pos.y << "," << speed << "\n";
    sBeaconLog.flush();
}

void BrakeApp::logReaction(int trigSnd, bool trigAttacker, int trigType,
                            bool eebl, bool wasSpecMode,
                            double targetSpeed, double currentSpeed,
                            double distance, double delaySec) {
    if (!sReactionLog.is_open()) return;
    sReactionLog
        << simTime().dbl() << "," << mobility->getExternalId() << ","
        << trigSnd << "," << (trigAttacker ? 1 : 0) << "," << trigType << ","
        << (eebl ? 1 : 0) << "," << (wasSpecMode ? 1 : 0) << ","
        << currentSpeed << "," << targetSpeed << ","
        << distance << "," << delaySec << "\n";
    sReactionLog.flush();
}

void BrakeApp::logAlert(int trigSnd, bool trigAttacker, int trigType, double delaySec) {
    if (!sAlertLog.is_open()) return;
    sAlertLog << simTime().dbl() << "," << mobility->getExternalId() << ","
              << trigSnd << "," << (trigAttacker ? 1 : 0) << ","
              << trigType << "," << delaySec << "\n";
    sAlertLog.flush();
}
