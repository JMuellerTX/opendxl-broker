#!/bin/bash

DXLBROKER_DIR=/dxlbroker/bin/
DXLBROKER_APP=/dxlbroker/bin/dxlbroker
DVOL=/dxlbroker-volume
DVOL_CONFIG_DIR=$DVOL/config
DVOL_CONFIG_FILE=$DVOL_CONFIG_DIR/dxlbroker.conf

runuser -g dxl dxl /dxlbroker/startup.sh || exit 1

# Run the DXL broker (exec so signals are delivered directly to the process)
cd "$DXLBROKER_DIR" || { echo "Unable to change to DXL broker directory." >&2; exit 1; }
exec "$DXLBROKER_APP" --config "$DVOL_CONFIG_FILE"
