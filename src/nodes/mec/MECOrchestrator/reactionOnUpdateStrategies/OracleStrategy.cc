#include "OracleStrategy.h"

#include "apps/mec/EdgePerfApp/UEPerfApp.h"
#include "nodes/mec/MECOrchestrator/ApplicationDescriptor/ApplicationDescriptor.h"
#include "nodes/mec/MECOrchestrator/MECOMessages/MECOrchestratorMessages_m.h"
#include "nodes/mec/MECPlatformManager/MecPlatformManager.h"

#include "inet/networklayer/common/L3AddressResolver.h"

namespace simu5g {

using namespace omnetpp;

OracleStrategy::OracleStrategy(IOrchestratorApi* api, cSimpleModule* owner, MecAppRegistry* registry,
                               MecAppLifecycleManager* lifecycleManager, const std::vector<cModule*>& mecHosts)
    : RemoveOnExit(api), owner_(owner), registry_(registry), lifecycleManager_(lifecycleManager),
      mecHosts_(mecHosts)
{
    // Signals travel up the module tree, so subscribing at the network receives
    // them from every car, including the ones that enter later.
    network_ = getSimulation()->getSystemModule();
    servingCellSignal_ = cComponent::registerSignal("servingCell");
    network_->subscribe(servingCellSignal_, this);
}

OracleStrategy::~OracleStrategy()
{
    if (network_->isSubscribed(servingCellSignal_, this))
        network_->unsubscribe(servingCellSignal_, this);
}

std::string OracleStrategy::getServingHost(const std::string& ueAddress) const
{
    auto it = servingHost_.find(ueAddress);
    return it != servingHost_.end() && it->second != nullptr ? it->second->getName() : "";
}

// Called by the radio, in the middle of its handover code. Only takes note of
// the change; the work is done by a message with no delay, which runs in the
// orchestrator at the same simulated time, once the radio has finished.
void OracleStrategy::receiveSignal(cComponent* source, simsignal_t signalID, intval_t cellId, cObject*)
{
    // Each car also has an LTE radio, which is not used and always reports 0.
    if (signalID != servingCellSignal_ || !source->isName("nrPhy"))
        return;

    // car.cellularNic.nrPhy
    int carId = check_and_cast<cModule*>(source)->getParentModule()->getParentModule()->getId();

    // The signal is also repeated at every position update.
    auto it = servingCell_.find(carId);
    if (it != servingCell_.end() && it->second == cellId)
        return;
    servingCell_[carId] = cellId;

    cContextSwitcher inOrchestrator(owner_);
    cMessage* msg = new cMessage("OracleCellChange");
    msg->addPar("carId") = carId;
    owner_->scheduleAt(simTime(), msg);
}

// The orchestrator deletes the message when this returns.
void OracleStrategy::handleScheduledEvent(cMessage* msg)
{
    if (msg->isName("OracleCellChange"))
        handleCellChange((int)msg->par("carId").longValue());
    else if (msg->isName("OracleRelease"))
        handleRelease((int)msg->par("releaseId").longValue());
}

void OracleStrategy::handleCellChange(int carId)
{
    cModule* car = getSimulation()->getModule(carId);
    if (car == nullptr)
        return;   // left the simulation in this same instant

    std::string ueAddress = inet::L3AddressResolver().addressOf(car).str();
    long cellId = servingCell_[carId];

    // Cell 0 means attached to nothing: the application stays where it is.
    servingHost_[ueAddress] = cellId > 0 ? findHostOfCell(cellId) : nullptr;

    align(ueAddress, carId);
}

void OracleStrategy::align(const std::string& ueAddress, int carId)
{
    auto serving = servingHost_.find(ueAddress);
    if (serving == servingHost_.end() || serving->second == nullptr)
        return;
    cModule* newHost = serving->second;

    auto lookup = registry_->findAppByUeAddress(ueAddress);
    if (!lookup.found || lookup.appEntry->mecHost == newHost)
        return;   // no application yet, or already in the right place

    cModule* car = getSimulation()->getModule(carId);
    if (car == nullptr)
        return;

    UEPerfApp* ueApp = nullptr;
    for (cModule::SubmoduleIterator it(car); !it.end() && ueApp == nullptr; ++it)
        ueApp = dynamic_cast<UEPerfApp*>(*it);
    if (ueApp == nullptr)
        throw cRuntimeError("OracleStrategy::align - %s has no UEPerfApp to redirect", car->getFullPath().c_str());

    // Kept before the registry entry is changed to the new host.
    cModule* oldHost = lookup.appEntry->mecHost;
    cModule* oldMecpm = lookup.appEntry->mecpm;
    int mecUeAppID = lookup.appEntry->mecUeAppID;

    OrchestrationDecision decision;
    decision.decidedAt = simTime();
    decision.observedAt = simTime();
    decision.ueAddress = ueAddress;
    decision.trigger = DecisionTrigger::ActualHandover;
    decision.kind = DecisionKind::Migrate;
    decision.fromMEHId = oldHost->getName();
    decision.toMEHId = newHost->getName();

    // 1. Create the new instance, with the same request a migration makes.
    const ApplicationDescriptor* appDesc = lifecycleManager_->getApplicationDescriptor(lookup.appEntry->appDId);
    if (appDesc == nullptr)
        throw cRuntimeError("OracleStrategy::align - no descriptor for application %s", lookup.appEntry->appDId.c_str());

    CreateAppMessage* createAppMsg = new CreateAppMessage();
    createAppMsg->setUeAppID(mecUeAppID);
    createAppMsg->setMEModuleName(appDesc->getAppName().c_str());
    createAppMsg->setMEModuleType(appDesc->getAppProvider().c_str());
    createAppMsg->setRequiredCpu(appDesc->getVirtualResources().cpu);
    createAppMsg->setRequiredRam(appDesc->getVirtualResources().ram);
    createAppMsg->setRequiredDisk(appDesc->getVirtualResources().disk);
    createAppMsg->setRequiredService(appDesc->getOmnetppServiceRequired().empty()
                                     ? "NULL" : appDesc->getOmnetppServiceRequired().c_str());
    createAppMsg->setContextId(lifecycleManager_->getContextIdCounter());

    MecPlatformManager* newMecpm = check_and_cast<MecPlatformManager*>(newHost->getSubmodule("mecPlatformManager"));
    MecAppInstanceInfo* appInfo = newMecpm->instantiateMEApp(createAppMsg);   // deletes the message

    if (appInfo == nullptr || !appInfo->status) {
        // The host is full, or still holds this user's previous instance because
        // the user came back before the release delay passed. The second case is
        // solved in handleRelease(), which tries again.
        delete appInfo;
        failedMoves_++;
        decision.outcome = DecisionOutcome::Failed;
        decision.reason = "could not create the instance on the new host";
        api_->recordDecision(decision);
        return;
    }
    lifecycleManager_->incrementContextIdCounter();
    registry_->recordMigration(lookup.contextId, newHost, appInfo);

    // 2. Redirect the UE, in this same instant.
    ueApp->switchMecApp(appInfo->endPoint.addr, appInfo->endPoint.port);
    delete appInfo;

    // 3. Remove the old instance after the release delay.
    int releaseId = nextRelease_++;
    pendingReleases_[releaseId] = {oldMecpm, mecUeAppID, ueAddress, carId};
    cMessage* release = new cMessage("OracleRelease");
    release->addPar("releaseId") = releaseId;
    owner_->scheduleAt(simTime() + ueApp->par("releaseDelay").doubleValue(), release);

    moves_++;
    decision.outcome = DecisionOutcome::Success;
    api_->recordDecision(decision);
}

void OracleStrategy::handleRelease(int releaseId)
{
    PendingRelease release = pendingReleases_.at(releaseId);
    pendingReleases_.erase(releaseId);

    DeleteAppMessage* deleteAppMsg = new DeleteAppMessage();
    deleteAppMsg->setUeAppID(release.mecUeAppID);
    check_and_cast<MecPlatformManager*>(release.mecpm)->terminateMEApp(deleteAppMsg);   // deletes the message

    // Does nothing unless a move failed while this instance was still there.
    align(release.ueAddress, release.carId);
}

cModule* OracleStrategy::findHostOfCell(long cellId)
{
    auto known = hostOfCell_.find(cellId);
    if (known != hostOfCell_.end())
        return known->second;

    // bsList names the base stations of each host, as in the ini file.
    for (cModule* host : mecHosts_) {
        cStringTokenizer names(host->par("bsList").stringValue(), ", ");
        while (names.hasMoreTokens()) {
            cModule* bs = getSimulation()->findModuleByPath(names.nextToken());
            if (bs != nullptr && bs->par("macNodeId").intValue() == cellId) {
                hostOfCell_[cellId] = host;
                return host;
            }
        }
    }
    throw cRuntimeError("OracleStrategy::findHostOfCell - no MEC host has cell %ld in its bsList", cellId);
}

// oracleFailedMoves should be 0. Any other value means that some users were not
// aligned, so the run is not the best case it is meant to be.
void OracleStrategy::onRunFinished()
{
    owner_->recordScalar("oracleMoves", moves_);
    owner_->recordScalar("oracleFailedMoves", failedMoves_);
}

}
