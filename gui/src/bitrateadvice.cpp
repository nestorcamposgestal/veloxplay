// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "bitrateadvice.h"
#include "settings.h"

#include <chiaki/time.h>

#include <QDateTime>
#include <QJsonObject>

namespace
{
// How long an answer, or a bitrate that was too much, is remembered. The network may change
constexpr qint64 REMEMBER_SECONDS = 14 * 24 * 3600;
// How close to a bitrate that was too much it goes again
constexpr unsigned int BELOW_TOO_MUCH_PERCENT = 85;

const QString key_suggestion = QStringLiteral("suggestion");

qint64 Now()
{
	return QDateTime::currentSecsSinceEpoch();
}

// The stored value while it is recent, or 0
unsigned int Recent(const QJsonObject &notes, const QString &name)
{
	return notes.value(name + "_until").toInteger() > Now() ? static_cast<unsigned int>(notes.value(name).toInteger()) : 0;
}

void Remember(QJsonObject &notes, const QString &name, unsigned int bitrate)
{
	notes[name] = static_cast<qint64>(bitrate);
	notes[name + "_until"] = Now() + REMEMBER_SECONDS;
}
}

BitrateAdvice::BitrateAdvice(Settings *settings, const QString &connection, const ChiakiConnectVideoProfile &profile, ChiakiLog *log)
	: settings(settings), connection(connection), profile(profile), log(log)
{
	chiaki_bitrate_advisor_init(&advisor, profile.bitrate);
}

void BitrateAdvice::Update(ChiakiConnectionStats *stats)
{
	ChiakiConnectionCounters counters;
	chiaki_connection_stats_get(stats, &counters);
	chiaki_bitrate_advisor_update(&advisor, &counters, chiaki_time_now_monotonic_us());
}

void BitrateAdvice::Finish(ChiakiConnectionStats *stats, bool hardware_decoder)
{
	Update(stats);
	if(!advisor.seconds)
		return;

	// {"suggestion": {...}, "local_ps5": {"too_much": kbps, "no_raise": kbps, "no_lower": kbps, "..._until": time}}
	QJsonObject advice_notes = settings->GetBitrateAdvice();
	QJsonObject notes = advice_notes.value(connection).toObject();

	unsigned int bitrate_max = chiaki_bitrate_advice_max(profile.height);
	if(const unsigned int too_much = Recent(notes, "too_much"))
		bitrate_max = qMin(bitrate_max, too_much * BELOW_TOO_MUCH_PERCENT / 100);
	ChiakiBitrateAdvice advice;
	chiaki_bitrate_advisor_result(&advisor, bitrate_max, &advice);

	const bool raise = advice.reason == CHIAKI_BITRATE_ADVICE_RAISE;
	const bool lower = advice.reason == CHIAKI_BITRATE_ADVICE_LOWER;
	const char *not_asked = "no";
	if(raise && settings->GetStreamProfile() == StreamProfile::Competitive)
		not_asked = "competitive_profile"; // the lowest latency above all
	else if(raise && !hardware_decoder)
		not_asked = "software_decoder"; // more bits are more work for the processor
	else if((raise || lower) && Recent(notes, raise ? "no_raise" : "no_lower") == profile.bitrate)
		not_asked = "refused_before";
	const bool ask = (raise || lower) && !strcmp(not_asked, "no");

	const ChiakiConnectionCounters &total = advisor.total;
	CHIAKI_LOGI(log, "[bitrate] connection=%s asked_kbps=%u used_kbps=%u seconds=%u seconds_used=%u seconds_bad=%u"
		" frames=%llu frames_failed=%llu packets_lost_pct=%.3f arrival_p50_ms=%.2f arrival_p95_ms=%.2f"
		" max_kbps=%u advice=%s suggested_kbps=%u added_ms=%.2f ask=%s",
		connection.toUtf8().constData(), profile.bitrate, advice.used_kbps,
		advisor.seconds, advisor.seconds_used, advisor.seconds_bad,
		static_cast<unsigned long long>(total.frames), static_cast<unsigned long long>(total.frames_failed),
		total.packets ? 100.0 * static_cast<double>(total.packets_lost) / static_cast<double>(total.packets) : 0.0,
		advice.arrival_p50_us / 1000.0, advice.arrival_p95_us / 1000.0,
		bitrate_max, chiaki_bitrate_advice_reason_string(advice.reason), advice.bitrate, advice.added_us / 1000.0,
		ask ? "yes" : not_asked);

	if(lower)
	{
		Remember(notes, "too_much", profile.bitrate);
		advice_notes[connection] = notes;
	}
	if(ask)
	{
		advice_notes[key_suggestion] = QJsonObject {
			{ "connection", connection },
			{ "from", static_cast<qint64>(profile.bitrate) },
			{ "to", static_cast<qint64>(advice.bitrate) },
			{ "seconds", static_cast<qint64>(advisor.seconds) },
			{ "badPercent", 100.0 * advisor.seconds_bad / advisor.seconds },
			{ "addedMs", advice.added_us / 1000.0 }
		};
	}
	else if(advice.reason != CHIAKI_BITRATE_ADVICE_TOO_SHORT
		&& advice_notes.value(key_suggestion).toObject().value("connection").toString() == connection)
		advice_notes.remove(key_suggestion); // an older one that was not answered and no longer holds
	settings->SetBitrateAdvice(advice_notes);
}

QVariantMap BitrateAdvice::Pending(Settings *settings)
{
	if(!settings->GetBitrateSuggestionEnabled())
		return {};
	const QJsonObject suggestion = settings->GetBitrateAdvice()[key_suggestion].toObject();
	const unsigned int from = static_cast<unsigned int>(suggestion["from"].toInteger());
	// It is about a bitrate that may have been changed since then
	if(!from || settings->GetVideoProfile(suggestion["connection"].toString()).bitrate != from)
		return {};
	return suggestion.toVariantMap();
}

void BitrateAdvice::Answer(Settings *settings, bool accepted)
{
	const QVariantMap suggestion = Pending(settings);
	if(suggestion.isEmpty())
		return;
	const QString connection = suggestion["connection"].toString();
	const unsigned int from = suggestion["from"].toUInt();
	const unsigned int to = suggestion["to"].toUInt();
	QJsonObject advice_notes = settings->GetBitrateAdvice();
	advice_notes.remove(key_suggestion);
	if(accepted)
		settings->SetBitrate(connection, to);
	else
	{
		QJsonObject notes = advice_notes.value(connection).toObject();
		Remember(notes, to > from ? "no_raise" : "no_lower", from);
		advice_notes[connection] = notes;
	}
	settings->SetBitrateAdvice(advice_notes);
}
