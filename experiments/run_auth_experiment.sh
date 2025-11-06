#!/usr/bin/env bash
# experiments/run_auth_experiment.sh
#
# Run the scenario_auth_to_bs executable with reasonable defaults, capture logs,
# and collect outputs into a timestamped results folder.
#
# Usage:
#   ./run_auth_experiment.sh [BUILD_DIR] [OUT_ROOT] [NUM_NODES] [SIM_TIME] [REPEATS]
#
# Examples:
#   ./run_auth_experiment.sh           # uses ./build, ./experiments/results, 3 nodes, 10s, 1 repeat
#   ./run_auth_experiment.sh ../build  # point to custom build dir
#   ./run_auth_experiment.sh build results 10 60 5
#

set -euo pipefail

# Defaults
BUILD_DIR="${1:-./build}"                      # where cmake --build was run
OUT_ROOT="${2:-./experiments/results}"         # base output folder
NUM_NODES="${3:-3}"
SIM_TIME="${4:-10}"
REPEATS="${5:-1}"

BIN_NAME="scenario_auth_to_bs"

timestamp() {
  date +"%Y%m%d-%H%M%S"
}

# Resolve full path to binary
# try common locations:
CANDIDATES=(
  "${BUILD_DIR}/${BIN_NAME}"
  "${BUILD_DIR}/bin/${BIN_NAME}"
  "${BUILD_DIR}/src/main/${BIN_NAME}"
  "${BUILD_DIR}/Release/${BIN_NAME}"
  "./${BIN_NAME}"
)

BIN_PATH=""
for p in "${CANDIDATES[@]}"; do
  if [ -x "$p" ]; then
    BIN_PATH="$p"
    break
  fi
done

if [ -z "$BIN_PATH" ]; then
  echo "ERROR: Could not find executable ${BIN_NAME} in BUILD_DIR=${BUILD_DIR}."
  echo "Please build the project (cmake --build ...) and point BUILD_DIR correctly."
  exit 2
fi

mkdir -p "${OUT_ROOT}"

echo "Using binary: ${BIN_PATH}"
echo "Output root: ${OUT_ROOT}"
echo "Nodes=${NUM_NODES}, simTime=${SIM_TIME}, repeats=${REPEATS}"

for run in $(seq 1 "${REPEATS}"); do
  ts="$(timestamp)"
  RUN_DIR="${OUT_ROOT}/run-n${NUM_NODES}-t${SIM_TIME}s-${ts}-r${run}"
  mkdir -p "${RUN_DIR}"

  LOG_STDOUT="${RUN_DIR}/stdout.log"
  LOG_STDERR="${RUN_DIR}/stderr.log"
  ENV_LOG="${RUN_DIR}/env.txt"

  echo "==== Run ${run}/${REPEATS} at ${ts} ====" | tee "${RUN_DIR}/run.info"
  echo "Command: ${BIN_PATH} --nNodes=${NUM_NODES} --simTime=${SIM_TIME}" | tee -a "${RUN_DIR}/run.info"

  # record environment
  echo "Build dir: ${BUILD_DIR}" > "${ENV_LOG}"
  echo "PATH: ${PATH}" >> "${ENV_LOG}"
  echo "Date: $(date -u +"%Y-%m-%dT%H:%M:%SZ")" >> "${ENV_LOG}"
  uname -a >> "${ENV_LOG}"
  echo "" >> "${ENV_LOG}"

  # Run the scenario (stdout/stderr captured)
  "${BIN_PATH}" --nNodes="${NUM_NODES}" --simTime="${SIM_TIME}" \
      > "${LOG_STDOUT}" 2> "${LOG_STDERR}" || true

  # Collect known artifacts: FlowMonitor XML, CSVs, energy outputs
  # (scenarios should write them to the current working directory or to a path you configure)
  echo "Collecting artifacts..."

  # common artifact patterns to gather
  patterns=(
    "flowmon*.xml"
    "*.csv"
    "flows.csv"
    "energy.csv"
    "crypto.csv"
    "metrics_*.xml"
    "*.pcap"
  )

  for pat in "${patterns[@]}"; do
    shopt -s nullglob
    for f in ${pat}; do
      cp -v "$f" "${RUN_DIR}/" || true
    done
    shopt -u nullglob
  done

  # If scenario writes outputs to current dir, move them; otherwise nothing to do.
  # Also copy stdout/stderr and run.info are already in RUN_DIR.
  cp -v "${LOG_STDOUT}" "${RUN_DIR}/" || true
  cp -v "${LOG_STDERR}" "${RUN_DIR}/" || true

  echo "Run ${run} finished. Results stored in ${RUN_DIR}"
done

echo "All runs complete. Results are under ${OUT_ROOT}"
