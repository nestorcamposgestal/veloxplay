#!/bin/bash
# setting.sh <name> <value>: writes one of the app's settings, such as "render_backend d3d11"
"$(dirname "$0")/run.sh" 20 reg add 'HKCU\Software\Chiaki\Chiaki\settings' /v "$1" /t REG_SZ /d "$2" /f >/dev/null 2>&1
