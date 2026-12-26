// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_POWERMODE_H
#define CHIAKI_POWERMODE_H

#include <chiaki/log.h>

/**
 * Windows only: writes to the log the power mode of Windows (best power efficiency, balanced, best
 * performance...) and whether the computer is plugged in, when a session starts and each time that the
 * mode changes. An integrated graphics card is much slower when it saves power, so without this the
 * times in the log of two sessions can't be compared. It changes nothing in the computer. On other
 * systems it does nothing.
 */
class PowerModeLog
{
	public:
		explicit PowerModeLog(ChiakiLog *log);
		~PowerModeLog();
		PowerModeLog(const PowerModeLog &) = delete;
		PowerModeLog &operator=(const PowerModeLog &) = delete;

		/// Nothing goes to the log after this returns. Safe to call more than once.
		void Stop();

	private:
		void *library = nullptr;
		void *registration = nullptr;
};

#endif // CHIAKI_POWERMODE_H
