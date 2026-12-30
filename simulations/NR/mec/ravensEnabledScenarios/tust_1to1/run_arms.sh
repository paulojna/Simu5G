#!/bin/bash
#
# Run one evaluation arm. (P1_CollectHistory has its own script.)
#
# Usage:
#   ./run_arms.sh P2_Reactive               # runs 0-47 (4 rounds of 12)
#   ./run_arms.sh P7_OracleHandover
#   ./run_arms.sh P3_Proactive
#   ./run_arms.sh P4_ProactiveNoFallback
#   ./run_arms.sh P2_Reactive 0 9           # override the range
#
# Run it inside tmux. Re-running skips repetitions that already finished.

CONFIG=$1
START_RUN=${2:-0}
END_RUN=${3:-47}

MAX_JOBS=12

# The same INET and Veins the library is linked with. Loading another copy of
# Veins next to it puts the same code in memory twice.
INET=../../../../../../inet4.5
VEINS=../../../../../../veins-5.3.1
VEINS_INET=$VEINS/subprojects/veins_inet

if [ -z "$CONFIG" ]; then
    echo "usage: $0 <config> [start] [end]"
    exit 1
fi

mkdir -p logs

# veins_launchd must be up; it forks per client and gives each run its own SUMO.
if ! pgrep -f veins_launchd > /dev/null; then
    echo "ERROR: veins_launchd is not running. Start it first:"
    echo "  $VEINS/bin/veins_launchd -c sumo -vv &"
    exit 1
fi

# A proactive run with no model server does not fail - it quietly becomes
# reactive and writes plausible, wrong results. Refuse to start instead.
case "$CONFIG" in *Proactive*)
    if ! (echo > /dev/tcp/localhost/5001) 2>/dev/null; then
        echo "ERROR: $CONFIG needs the prediction server on localhost:5001."
        echo "Nothing is listening. Without it the run silently goes reactive."
        exit 1
    fi
esac

echo "Config: $CONFIG   runs $START_RUN-$END_RUN   $MAX_JOBS at a time"

for r in $(seq $START_RUN $END_RUN); do
    # Already done? skip. Lets you re-run after an interruption.
    if ls results/"$CONFIG"/*-"$r".sca > /dev/null 2>&1; then
        echo "Run $r already complete, skipping"
        continue
    fi

    while [ $(jobs -r | wc -l) -ge $MAX_JOBS ]; do
        sleep 5
    done

    echo "Starting run $r"
    opp_run -r $r -c $CONFIG -m -u Cmdenv \
        -n ../../../../../emulation:../../../..:../../../../../src:$INET/examples:$INET/showcases:$INET/src:$INET/tests/validation:$INET/tests/networks:$INET/tutorials:$VEINS/examples/veins:$VEINS/src/veins:$VEINS_INET/src/veins_inet:$VEINS_INET/examples/veins_inet \
        -x 'inet.applications.voipstream;inet.common.selfdoc;inet.emulation;inet.examples.emulation;inet.examples.voipstream;inet.linklayer.configurator.gatescheduling.z3;inet.showcases.emulation;inet.showcases.visualizer.osg;inet.transportlayer.tcp_lwip;inet.visualizer.osg' \
        --image-path=../../../../../images:$INET/images:$VEINS/images:$VEINS_INET/images \
        -l ../../../../../src/simu5g \
        -l $INET/src/INET \
        -l $VEINS/src/veins \
        -l $VEINS_INET/src/veins_inet \
        -s \
        --cmdenv-redirect-output=false \
        --record-eventlog=false \
        --cmdenv-express-mode=true \
        omnetpp.ini > logs/${CONFIG}_$r.log 2>&1 &
done

wait

DONE=$(ls results/"$CONFIG"/*.sca 2>/dev/null | wc -l)
echo "Finished: $DONE runs have results in results/$CONFIG/"
