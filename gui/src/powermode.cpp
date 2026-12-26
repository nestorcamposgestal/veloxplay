// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "powermode.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>

#include <iterator>

namespace
{
// Windows 10 1809 or later, so they are looked up when they are needed. The names are those of
// EFFECTIVE_POWER_MODE in powersetting.h, in its order.
using ModeCallback = VOID (WINAPI *)(int mode, VOID *context);
using RegisterFunction = HRESULT (WINAPI *)(ULONG version, ModeCallback callback, VOID *context, VOID **registration);
using UnregisterFunction = HRESULT (WINAPI *)(VOID *registration);
constexpr ULONG ALL_MODES = 2; // EFFECTIVE_POWER_MODE_V2
constexpr const char *mode_names[] = { "battery_saver", "best_efficiency", "balanced", "high_performance",
	"best_performance", "game_mode", "mixed_reality" };

void Write(ChiakiLog *log, const char *mode)
{
	SYSTEM_POWER_STATUS status = {};
	const char *plugged = "unknown";
	if(GetSystemPowerStatus(&status) && status.ACLineStatus <= 1)
		plugged = status.ACLineStatus ? "1" : "0";
	CHIAKI_LOGI(log, "[power] mode=%s plugged=%s", mode, plugged);
}

// Windows calls it with the mode that there is right after registering, and with each change
VOID WINAPI ModeChanged(int mode, VOID *context)
{
	Write(static_cast<ChiakiLog *>(context), mode >= 0 && mode < static_cast<int>(std::size(mode_names)) ? mode_names[mode] : "unknown");
}
}
#endif

PowerModeLog::PowerModeLog(ChiakiLog *log)
{
#ifdef Q_OS_WIN
	HMODULE powrprof = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	const auto add = powrprof ? reinterpret_cast<RegisterFunction>(reinterpret_cast<void *>(
		GetProcAddress(powrprof, "PowerRegisterForEffectivePowerModeNotifications"))) : nullptr;
	if(!add || FAILED(add(ALL_MODES, ModeChanged, log, &registration)))
	{
		registration = nullptr;
		Write(log, "unknown");
	}
	library = powrprof;
#else
	Q_UNUSED(log)
#endif
}

PowerModeLog::~PowerModeLog()
{
	Stop();
}

void PowerModeLog::Stop()
{
#ifdef Q_OS_WIN
	if(registration)
	{
		// It waits for a call that is running
		const auto remove = reinterpret_cast<UnregisterFunction>(reinterpret_cast<void *>(
			GetProcAddress(static_cast<HMODULE>(library), "PowerUnregisterFromEffectivePowerModeNotifications")));
		if(remove)
			remove(registration);
		registration = nullptr;
	}
	if(library)
		FreeLibrary(static_cast<HMODULE>(library));
	library = nullptr;
#endif
}
