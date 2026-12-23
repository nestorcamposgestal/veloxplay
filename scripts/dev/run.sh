#!/bin/bash
# run.sh <seconds> <exe> [arguments]: runs a Windows program of $WINENV, for that long at most.
# XENV="NAME=value ..." adds environment variables; DX=b uses Wine's Direct3D instead of DXVK
T=$1; shift
exec env -i HOME="$WINENV/home" PATH=/usr/bin:/bin DISPLAY="${DISPLAY:-:78}" LANG=C.UTF-8 \
	QT_ASSUME_STDERR_HAS_CONSOLE=1 WINEDEBUG="${WINEDEBUG:--all,warn+seh}" \
	WINEDLLOVERRIDES="mscoree,mshtml=;mscms=n;d3dcompiler_47=n;d3d11,dxgi=${DX:-n}" \
	WINEPATH="Z:$(echo "$WINENV/root/ucrt64/bin" | tr / '\\')" \
	DXVK_LOG_LEVEL="${DXVK_LOG_LEVEL:-warn}" DXVK_LOG_PATH=none $XENV timeout "$T" "${WINE:-/usr/lib/wine/wine64}" "$@"
