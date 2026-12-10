#!/bin/bash
set -e

# Configuration
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# v1 (required): the zkey and the folder with the witness binaries zkLogin and zkLogin.dat.
ZKEY_PATH="${ZKEY_PATH:-$SCRIPT_DIR/binaries/zkLogin.zkey}"
WITNESS_BINARIES_PATH="${WITNESS_BINARIES_PATH:-$SCRIPT_DIR/binaries}"
# v2 (optional): the zkey and the witness graph. If they are not set, /v2/input is off.
ZKEY_V2_PATH="${ZKEY_V2_PATH:-}"
WITNESS_GRAPH_V2_PATH="${WITNESS_GRAPH_V2_PATH:-}"
SERVER_PORT="${SERVER_PORT:-8080}"
LOG_FILE="${LOG_FILE:-/tmp/prover.log}"

cd "$SCRIPT_DIR"

echo "=== Configuration ==="
echo "ZKEY_PATH: $ZKEY_PATH"
echo "WITNESS_BINARIES_PATH: $WITNESS_BINARIES_PATH"
echo "ZKEY_V2_PATH: $ZKEY_V2_PATH"
echo "WITNESS_GRAPH_V2_PATH: $WITNESS_GRAPH_V2_PATH"
echo "SERVER_PORT: $SERVER_PORT"
echo "LOG_FILE: $LOG_FILE"
echo ""

# Validate required files exist
if [ ! -f "$ZKEY_PATH" ]; then
    echo "ERROR: ZKEY file not found at $ZKEY_PATH"
    exit 1
fi

if [ ! -f "$WITNESS_BINARIES_PATH/zkLogin" ] || [ ! -f "$WITNESS_BINARIES_PATH/zkLogin.dat" ]; then
    echo "ERROR: zkLogin or zkLogin.dat not found in $WITNESS_BINARIES_PATH"
    exit 1
fi

if [ -n "$ZKEY_V2_PATH" ] || [ -n "$WITNESS_GRAPH_V2_PATH" ]; then
    if [ ! -f "$ZKEY_V2_PATH" ] || [ ! -f "$WITNESS_GRAPH_V2_PATH" ]; then
        echo "ERROR: set both ZKEY_V2_PATH and WITNESS_GRAPH_V2_PATH to existing files, or neither"
        exit 1
    fi
fi

if [ ! -f "$SCRIPT_DIR/build/proverServer" ]; then
    echo "ERROR: proverServer binary not found. Please build first:"
    echo "  npm install && npx task createFieldSources && npx task buildPistache && npx task buildWitnesscalc && npx task buildProverServer"
    exit 1
fi

# Kill any existing server
echo "Stopping any existing server..."
pkill -f "proverServer" || true
screen -S rapidsnark -X quit 2>/dev/null || true
sleep 1

# Start server
echo "Starting server..."
rm -f "$LOG_FILE"
screen -dmS rapidsnark bash -c \
  "cd $SCRIPT_DIR && \
   ZKEY=$ZKEY_PATH \
   WITNESS_BINARIES=$WITNESS_BINARIES_PATH \
   ZKEY_V2=$ZKEY_V2_PATH \
   WITNESS_GRAPH_V2=$WITNESS_GRAPH_V2_PATH \
   PORT=$SERVER_PORT \
   LD_LIBRARY_PATH=$SCRIPT_DIR/depends/pistache/build/src:$SCRIPT_DIR/depends/circom-witnesscalc/target/release:\$LD_LIBRARY_PATH \
   ./build/proverServer 2>&1 | tee $LOG_FILE"

# Wait for server to be ready
echo "Waiting for server to start..."
for i in {1..120}; do
    if curl -s http://localhost:$SERVER_PORT/input > /dev/null 2>&1; then
        echo "✓ Server is ready on port $SERVER_PORT"
        echo "  Logs: $LOG_FILE"
        echo "  Screen session: rapidsnark"
        exit 0
    fi
    sleep 1
done

echo "ERROR: Server failed to start within 120 seconds"
echo "=== Server logs ==="
cat "$LOG_FILE"
exit 1
