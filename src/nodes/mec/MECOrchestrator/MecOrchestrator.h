
//
//                  Simu5G
//
// Authors: Giovanni Nardini, Giovanni Stea, Antonio Virdis (University of Pisa)
//
// This file is part of a software released under the license included in file
// "license.pdf". Please read LICENSE and README files before using it.
// The above files and the present reference are part of the software itself,
// and cannot be removed from it.
//

#ifndef __MECORCHESTRATORMANAGER_H_
#define __MECORCHESTRATORMANAGER_H_

// BINDER and UTILITIES
#include "common/LteCommon.h"
#include "common/binder/Binder.h" //to handle Car dynamically leaving the Network
#include "nodes/mec/utils/MecCommon.h"
#include <memory>

// UDP SOCKET for INET COMMUNICATION WITH UE APPs
#include "inet/networklayer/common/L3Address.h"
#include "inet/networklayer/common/L3AddressResolver.h"
#include "inet/transportlayer/contract/udp/UdpSocket.h"

#include <utility>

// MEAppPacket
#include "nodes/mec/MECPlatform/MEAppPacket_Types.h"
#include "nodes/mec/MECPlatform/MEAppPacket_m.h"

// Ravens Controller Updates
#include "apps/mec/RavensApps/RavensControlPacket_m.h"

#include "nodes/mec/MECOrchestrator/ApplicationDescriptor/ApplicationDescriptor.h"

// Services
#include "nodes/mec/MECOrchestrator/services/MecAppLifecycleManager/MecAppLifecycleManager.h"
#include "nodes/mec/MECOrchestrator/services/MecAppMigrationManager/MecAppMigrationManager.h"
#include "nodes/mec/MECOrchestrator/services/MecAppRegistry/MecAppRegistry.h"
#include "nodes/mec/MECOrchestrator/services/DecisionLogger/DecisionLogger.h"

// Interfaces
#include "nodes/mec/MECOrchestrator/interfaces/IOrchestrationApi.h"

namespace simu5g {

using namespace omnetpp;

struct mecAppMapEntry {
  int contextId;
  std::string appDId;
  std::string mecAppName;
  std::string mecAppIsntanceId;
  int mecUeAppID; // ID
  cModule
      *mecHost; // reference to the mecHost where the mec app has been deployed
  cModule *vim; // for virtualisationInfrastructureManager methods
  cModule *mecpm; // for mecPlatformManager methods

  std::string ueSymbolicAddres;
  inet::L3Address ueAddress; // for downstream using UDP Socket
  int uePort;
  inet::L3Address mecAppAddress; // for downstream using UDP Socket
  int mecAppPort;

  bool isEmulated;

  int lastAckStartSeqNum;
  int lastAckStopSeqNum;
};

class UALCMPMessage;
class MECOrchestratorMessage;
class SelectionPolicyBase;
class ReactionOnUpdate;
class LearningStrategy;
class OracleStrategy;

//
// This module implements the MEC orchestrator of a MEC system.
// It does not follow ETSI compliant APIs, but the it handles the lifecycle
// operations of the standard by using OMNeT++ features. Communications with the
// LCM proxy occur via connections, while the MEC hosts associated with the MEC
// system (and the MEC orchestrator) are managed with the mecHostList parameter.
// This MEC orchestrator provides:
//   - MEC app instantiation
//   - MEC app termination
//   - MEC app run-time onboarding
//

class MecOrchestrator : public cSimpleModule, public IOrchestratorApi {
  // Selection Policies modules access grants
  friend class SelectionPolicyBase;
  friend class MecServiceSelectionBased;
  friend class AvailableResourcesSelectionBased;
  friend class MecHostSelectionBased;
  friend class LocationSelectionBased;

  SelectionPolicyBase *mecHostSelectionPolicy_;
  ReactionOnUpdate *reactionOnUpdate_;

  // The same object as reactionOnUpdate_ when the Learning strategy is
  // configured, null otherwise. Held again under its own type because opening
  // and closing the engine's episode are not things a strategy does in general,
  // and a typed pointer says which strategy is running without asking.
  //
  // Not owned: reactionOnUpdate_ deletes it.
  LearningStrategy *learningStrategy_;

  // The same, for the Oracle strategy: it is asked where to place a new
  // application. Not owned either.
  OracleStrategy *oracleStrategy_;

  //------------------------------------
  // Binder module
  Binder *binder_;
  //------------------------------------

  std::vector<cModule *> mecHosts;
  // PERFORMANCE IMPROVEMENT: Index for O(1) MEC host lookup by name
  std::unordered_map<std::string, cModule*> mecHostIndex_;

  // NEW
  std::unique_ptr<MecAppRegistry> mecAppRegistry_;
  std::unique_ptr<MecAppLifecycleManager> mecAppLifecycleManager_;
  std::unique_ptr<MecAppMigrationManager> mecAppMigrationManager_;

  // One row per decision, for offline comparison between modes. Null when
  // decisionLogPath is left empty, which is the only way to run without it.
  std::unique_ptr<DecisionLogger> decisionLogger_;

  // The user view: where each user is according to confirmed RAVENS events,
  // enriched by telemetry when telemetry is on. Keyed by the user's bare IP —
  // the "acr:" prefix is stripped once where a message enters the orchestrator,
  // never inside the view. One row per user ever observed; an exit clears
  // currentMEH but keeps the row: "no longer anywhere" is a fact worth keeping.
  //
  // The two field pairs have one writer each and never mix: events own
  // currentMEH / lastEventAt, telemetry owns lastObservedMEH / lastSampleAt.
  // Where the user's *application* is lives in mecAppRegistry_, deliberately
  // apart — during a proactive migration the two legitimately disagree.
  struct UserPresence {
      std::string currentMEH;               // empty = exited; written by events only
      omnetpp::simtime_t lastEventAt = -1;  // observedAt of the event that wrote currentMEH
      std::string lastObservedMEH;          // telemetry enrichment; empty when telemetry is off
      omnetpp::simtime_t lastSampleAt = -1;
  };
  std::map<std::string, UserPresence> userPresence_;

  int contextIdCounter;

  double onboardingTime;
  double instantiationTime;
  double terminationTime;

  double migrationTime_;
  double migrationTimeout_;

public:
  MecOrchestrator();
  virtual ~MecOrchestrator();
  const ApplicationDescriptor *
  getApplicationDescriptorByAppName(std::string &appName) const;
  const std::map<std::string, ApplicationDescriptor> *
  getAllApplicationDescriptors() const;

  /*
   * This method registers the MEC service on all the Service Registry of the
   * MEC host associated with the MEC system
   *
   * @param ServiceDescriptor descriptor of the MEC service to register
   */
  void registerMecService(ServiceDescriptor &) const;
  // IOrchestratorApi methods
  void removeAppFromSystem(std::string ueAddress,
                           std::string oldMEHId) override;
  MigrationResult migrateApp(std::string ueAddress, std::string newMEHId,
                             std::string oldMEHId) override;
  // Destination second, source third — the order every caller passes and the
  // order the migration manager reads them in.
  MigrationResult checkIfMigrationIsNeeded(std::string ueAddress,
                                           std::string newMEHId,
                                           std::string oldMEHId) override;
  MigrationResult completeMigration(UALCMPMessage *ackMsg) override;
  std::string getAppCurrentMEH(std::string ueAddress) override;
  std::vector<AppPlacement> getAppPlacements() override;
  std::vector<UserPresenceRow> getUserPresence() override;
  void recordDecision(const OrchestrationDecision &decision) override;

  double getMigrationTime() const { return migrationTime_; }

  // What the configured strategy consumes from RAVENS. The Controller asks
  // these at startup and derives from the answers what it must collect and
  // what the Agents must send — configuration flows downward from the
  // orchestrator, so a run whose strategy needs predictions but whose Agents
  // send no telemetry cannot be expressed at all. Answered from the
  // reactionStrategy parameter rather than a member, so they are valid even
  // before this module's own initialize() has run.
  bool consumesPredictions();
  bool consumesTelemetry();

protected:
  virtual int numInitStages() const { return inet::NUM_INIT_STAGES; }
  void initialize(int stage);
  virtual void handleMessage(cMessage *msg);

  // Sends the engine the terminal marker, so the last action's consequence
  // reaches it instead of being lost with the run.
  virtual void finish() override;

  // Assembles the hosts, their cells and the cell positions, and opens the
  // engine's episode with them. Called at the end of initialize: it needs the
  // MEC host list and the onboarded application descriptors, both of which are
  // filled earlier in the same stage.
  void openLearningEpisode();

  void handleUALCMPMessage(cMessage *msg);

  // sending ACK_CREATE_CONTEXT_APP or ACK_DELETE_CONTEXT_APP
  void sendCreateAppContextAck(bool result, unsigned int requestSno,
                               int contextId = -1);
  void sendDeleteAppContextAck(bool result, unsigned int requestSno,
                               int contextId = -1);

  void sendMehChangeRequest(std::string ueAddress, std::string newMehId,
                            int newPort, unsigned int requestNumber);

  /*
   * This method selects the most suitable MEC host where to deploy the MEC app.
   * The policies for the choice of the MEC host refer both from computation
   * requirements and required MEC services.
   *
   * The current implementations of the method selects the MEC host based on the
   * availability of the required resources and the MEC host that also runs the
   * required MEC service (if any) has precedence among the others.
   *
   * @param ApplicationDescriptor with the computation and MEC services
   * requirements
   *
   * @return pointer to the MEC host compound module (if any, else nullptr)
   */
  cModule *findBestMecHost(const ApplicationDescriptor &);

  /*
   * MEC hosts associated to the MEC system are configured through the
   * mecHostList NED parameter. This method gets the references to them.
   */
  void getConnectedMecHosts();

  /*
   * The list of the MEC app descriptor to be onboarded at initialization time
   * is configured through the mecApplicationPackageList NED parameter. This
   * method loads the app descriptors in the mecApplicationDescriptors_ map
   *
   */
  void onboardApplicationPackages();

  /*
   * This method loads the app descriptors at runtime.
   *
   * @param ApplicationDescriptor with the computation and MEC services
   * requirements
   *
   * @return ApplicationDescriptor structure of the MEC app descriptor
   */
  const ApplicationDescriptor &onboardApplicationPackage(const char *fileName);
};

} // namespace simu5g

#endif
