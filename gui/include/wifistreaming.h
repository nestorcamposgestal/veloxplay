// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_WIFISTREAMING_H
#define CHIAKI_WIFISTREAMING_H

#include <chiaki/log.h>

#include <QString>

class Settings;

/**
 * Windows only: while a stream runs over Wi-Fi, ask the Wi-Fi driver to stop background
 * scans (each one takes the radio off the channel for a moment) and to use its media
 * streaming mode, through WlanSetInterface. Both are requests held by our WLAN client
 * handle: Restore() withdraws them and closes the handle, and Windows also drops them when
 * the handle goes away with the process. On other systems this does nothing.
 */
class WifiStreamingMode
{
	public:
		WifiStreamingMode(Settings *settings, ChiakiLog *log);
		~WifiStreamingMode();

		/// Apply to the interface that carries the route to host, if it is a connected Wi-Fi interface.
		void Apply(const QString &host);

		/// Withdraw what Apply() requested. Safe to call more than once.
		void Restore();

		/// If the last session ended without Restore() (a crash), withdraw the requests again
		/// for that interface. Call once at startup.
		static void RestoreAfterUncleanExit(Settings *settings);

	private:
		Settings *settings;
		ChiakiLog *log;
		void *wlan_handle = nullptr;
		QString interface_id;
		QString interface_name;
		bool scan_disabled = false;
		bool streaming_enabled = false;
};

#endif // CHIAKI_WIFISTREAMING_H
