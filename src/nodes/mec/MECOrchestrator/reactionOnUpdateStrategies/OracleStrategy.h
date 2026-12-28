#ifndef NODES_MEC_MECORCHESTRATOR_ORACLESTRATEGY_H_
#define NODES_MEC_MECORCHESTRATOR_ORACLESTRATEGY_H_

#include "RemoveOnExit.h"
#include "nodes/mec/MECOrchestrator/services/MecAppLifecycleManager/MecAppLifecycleManager.h"
#include "nodes/mec/MECOrchestrator/services/MecAppRegistry/MecAppRegistry.h"

#include <map>
#include <string>
#include <vector>

namespace simu5g {

// The oracle: the application is available on the new host at the exact moment
// the handover completes (t_s = t_h). No real system can do this. It is the best
// case the reactive and proactive strategies are compared with.
//
// It reacts to the handovers of its own run, read from the servingCell signal of
// the UE's NR radio. Nothing is replayed from another run, so it does not matter
// that two runs with the same seed have different handovers.
//
// At a handover, in the same simulated instant:
//   1. a new instance is created on the host of the new cell;
//   2. the UE application is given the new address directly, without a message;
//   3. the old instance is removed after the same release delay used by the
//      other strategies, so requests already on their way can still be answered.
//
// RAVENS is used only for confirmed exits, inherited from RemoveOnExit, so that
// applications are removed exactly as in the other strategies.
class OracleStrategy : public RemoveOnExit, public omnetpp::cListener
{
  public:
    OracleStrategy(IOrchestratorApi* api, omnetpp::cSimpleModule* owner, MecAppRegistry* registry,
                   MecAppLifecycleManager* lifecycleManager, const std::vector<omnetpp::cModule*>& mecHosts);
    virtual ~OracleStrategy();

    // The host of the cell serving this user now, or empty if it has none. Used
    // to place a new application, instead of the (later) view given by RAVENS.
    std::string getServingHost(const std::string& ueAddress) const;

    using omnetpp::cListener::receiveSignal;
    virtual void receiveSignal(omnetpp::cComponent* source, omnetpp::simsignal_t signalID,
                               omnetpp::intval_t cellId, omnetpp::cObject* details) override;

    virtual void handleScheduledEvent(omnetpp::cMessage* msg) override;
    virtual void onRunFinished() override;

  private:
    // An old instance waiting for its release delay to pass.
    struct PendingRelease {
        omnetpp::cModule* mecpm;
        int mecUeAppID;
        std::string ueAddress;
        int carId;
    };

    omnetpp::cSimpleModule* owner_;
    MecAppRegistry* registry_;
    MecAppLifecycleManager* lifecycleManager_;
    std::vector<omnetpp::cModule*> mecHosts_;

    omnetpp::cModule* network_;             // where the signal is subscribed
    omnetpp::simsignal_t servingCellSignal_;

    std::map<int, long> servingCell_;                        // car module id -> cell
    std::map<std::string, omnetpp::cModule*> servingHost_;   // UE address -> host (null = no cell)
    std::map<long, omnetpp::cModule*> hostOfCell_;           // cell -> host, filled on first use

    std::map<int, PendingRelease> pendingReleases_;
    int nextRelease_ = 0;

    long moves_ = 0;
    long failedMoves_ = 0;

    void handleCellChange(int carId);
    void handleRelease(int releaseId);

    // Moves the application to the host of the serving cell, if it is elsewhere.
    void align(const std::string& ueAddress, int carId);

    omnetpp::cModule* findHostOfCell(long cellId);
};

}

#endif /* NODES_MEC_MECORCHESTRATOR_ORACLESTRATEGY_H_ */
