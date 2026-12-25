// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_BITRATEADVICE_H
#define CHIAKI_GUI_BITRATEADVICE_H

#include <chiaki/connectionstats.h>
#include <chiaki/log.h>
#include <chiaki/session.h>

#include <QString>
#include <QVariantMap>

class Settings;

/**
 * If Settings::GetBitrateSuggestionEnabled(), watches the connection during a stream and, once it is
 * over, leaves a suggestion for the bitrate of the next one. It sends nothing, and never changes the bitrate by itself: the start screen asks, and Answer()
 * applies the reply. Each kind of connection ("local_ps5", "remote_ps5"...) has its own bitrate.
 */
class BitrateAdvice
{
	public:
		BitrateAdvice(Settings *settings, const QString &connection, const ChiakiConnectVideoProfile &profile, ChiakiLog *log);

		/// To be called about once a second. It copies a few hundred bytes and never waits for the video.
		void Update(ChiakiConnectionStats *stats);

		/// The stream is over: writes the "[bitrate]" line to the log and stores the suggestion, if any.
		void Finish(ChiakiConnectionStats *stats, bool hardware_decoder);

		/// from and to (kbps), seconds, badPercent and addedMs; empty when there is nothing to ask
		static QVariantMap Pending(Settings *settings);
		static void Answer(Settings *settings, bool accepted);

	private:
		Settings *settings;
		QString connection;
		ChiakiConnectVideoProfile profile;
		ChiakiLog *log;
		ChiakiBitrateAdvisor advisor;
};

#endif // CHIAKI_GUI_BITRATEADVICE_H
