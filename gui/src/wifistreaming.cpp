// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "wifistreaming.h"
#include "settings.h"

#include <QElapsedTimer>
#include <QUuid>

#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <wlanapi.h>
#endif

namespace
{
// What the startup check found, written to the log of the next session
QString unclean_exit_note;

#ifdef Q_OS_WIN
bool RouteInterfaceGuid(const QString &host, GUID *guid, const char **route_target)
{
	SOCKADDR_INET dest = {};
	const QByteArray host_utf8 = host.trimmed().toUtf8();
	if(!host_utf8.isEmpty() && inet_pton(AF_INET, host_utf8.constData(), &dest.Ipv4.sin_addr) == 1)
	{
		dest.Ipv4.sin_family = AF_INET;
		*route_target = "console";
	}
	else if(!host_utf8.isEmpty() && inet_pton(AF_INET6, host_utf8.constData(), &dest.Ipv6.sin6_addr) == 1)
	{
		dest.Ipv6.sin6_family = AF_INET6;
		*route_target = "console";
	}
	else
	{
		// Remote Play over the internet, or a host name: the stream follows the default
		// route. This only looks up the routing table; nothing is sent.
		dest.Ipv4.sin_family = AF_INET;
		inet_pton(AF_INET, "1.1.1.1", &dest.Ipv4.sin_addr);
		*route_target = "default";
	}

	DWORD if_index = 0;
	if(GetBestInterfaceEx(reinterpret_cast<sockaddr *>(&dest), &if_index) != NO_ERROR)
		return false;
	NET_LUID luid = {};
	if(ConvertInterfaceIndexToLuid(if_index, &luid) != NO_ERROR)
		return false;
	return ConvertInterfaceLuidToGuid(&luid, guid) == NO_ERROR;
}

DWORD SetInterfaceBool(HANDLE handle, const GUID *guid, WLAN_INTF_OPCODE opcode, BOOL value)
{
	return WlanSetInterface(handle, guid, opcode, sizeof(value), &value, nullptr);
}

// -1 when it cannot be read
int QueryInterfaceBool(HANDLE handle, const GUID *guid, WLAN_INTF_OPCODE opcode)
{
	DWORD size = 0;
	PVOID data = nullptr;
	if(WlanQueryInterface(handle, guid, opcode, nullptr, &size, &data, nullptr) != ERROR_SUCCESS || !data)
		return -1;
	const int value = size >= sizeof(BOOL) ? (*static_cast<BOOL *>(data) ? 1 : 0) : -1;
	WlanFreeMemory(data);
	return value;
}
#endif
}

WifiStreamingMode::WifiStreamingMode(Settings *settings, ChiakiLog *log)
	: settings(settings), log(log)
{
}

WifiStreamingMode::~WifiStreamingMode()
{
	Restore();
}

void WifiStreamingMode::Apply(const QString &host)
{
#ifdef Q_OS_WIN
	if(wlan_handle)
		return;
	if(!unclean_exit_note.isEmpty())
	{
		CHIAKI_LOGW(log, "[wifi] %s", unclean_exit_note.toUtf8().constData());
		unclean_exit_note.clear();
	}

	QElapsedTimer timer;
	timer.start();
	DWORD negotiated_version = 0;
	HANDLE handle = nullptr;
	DWORD err = WlanOpenHandle(2, nullptr, &negotiated_version, &handle);
	if(err != ERROR_SUCCESS)
	{
		// For one, ERROR_SERVICE_NOT_ACTIVE on a PC without Wi-Fi
		CHIAKI_LOGI(log, "[wifi] streaming_mode=skipped reason=wlan_unavailable error=%lu", err);
		return;
	}

	GUID guid = {};
	const char *route_target = "default";
	if(!RouteInterfaceGuid(host, &guid, &route_target))
	{
		CHIAKI_LOGW(log, "[wifi] streaming_mode=skipped reason=route_lookup_failed");
		WlanCloseHandle(handle, nullptr);
		return;
	}

	PWLAN_INTERFACE_INFO_LIST list = nullptr;
	err = WlanEnumInterfaces(handle, nullptr, &list);
	if(err != ERROR_SUCCESS || !list)
	{
		CHIAKI_LOGW(log, "[wifi] streaming_mode=skipped reason=enum_failed error=%lu", err);
		WlanCloseHandle(handle, nullptr);
		return;
	}
	bool found = false;
	WLAN_INTERFACE_STATE state = wlan_interface_state_not_ready;
	QString name;
	for(DWORD i = 0; i < list->dwNumberOfItems; i++)
	{
		const WLAN_INTERFACE_INFO &info = list->InterfaceInfo[i];
		if(IsEqualGUID(info.InterfaceGuid, guid))
		{
			found = true;
			state = info.isState;
			name = QString::fromWCharArray(info.strInterfaceDescription);
			break;
		}
	}
	WlanFreeMemory(list);
	if(!found)
	{
		CHIAKI_LOGI(log, "[wifi] streaming_mode=skipped reason=connection_not_wifi route=%s", route_target);
		WlanCloseHandle(handle, nullptr);
		return;
	}
	if(state != wlan_interface_state_connected)
	{
		CHIAKI_LOGI(log, "[wifi] streaming_mode=skipped reason=not_connected state=%d interface=\"%s\"",
				static_cast<int>(state), name.toUtf8().constData());
		WlanCloseHandle(handle, nullptr);
		return;
	}

	interface_id = QUuid(guid).toString();
	interface_name = name;
	// Leave a mark before changing anything, so that the next start knows if this
	// session did not get to Restore()
	settings->SetWifiStreamingPendingRestore(interface_id);

	const DWORD scan_err = SetInterfaceBool(handle, &guid, wlan_intf_opcode_background_scan_enabled, FALSE);
	const DWORD streaming_err = SetInterfaceBool(handle, &guid, wlan_intf_opcode_media_streaming_mode, TRUE);
	scan_disabled = scan_err == ERROR_SUCCESS;
	streaming_enabled = streaming_err == ERROR_SUCCESS;
	const int scan_now = QueryInterfaceBool(handle, &guid, wlan_intf_opcode_background_scan_enabled);
	const int streaming_now = QueryInterfaceBool(handle, &guid, wlan_intf_opcode_media_streaming_mode);

	const char *result = scan_disabled && streaming_enabled ? "on" : (scan_disabled || streaming_enabled ? "partial" : "failed");
	CHIAKI_LOGI(log, "[wifi] streaming_mode=%s interface=\"%s\" route=%s"
			" background_scan_off=%s error=%lu media_streaming_on=%s error=%lu"
			" now_background_scan=%d now_media_streaming=%d took_ms=%lld",
			result, interface_name.toUtf8().constData(), route_target,
			scan_disabled ? "ok" : "failed", scan_err,
			streaming_enabled ? "ok" : "failed", streaming_err,
			scan_now, streaming_now, static_cast<long long>(timer.elapsed()));

	if(!scan_disabled && !streaming_enabled)
	{
		WlanCloseHandle(handle, nullptr);
		settings->SetWifiStreamingPendingRestore(QString());
		return;
	}
	wlan_handle = handle;
#else
	Q_UNUSED(host);
	Q_UNUSED(settings);
	Q_UNUSED(log);
#endif
}

void WifiStreamingMode::Restore()
{
#ifdef Q_OS_WIN
	if(!wlan_handle)
		return;
	HANDLE handle = static_cast<HANDLE>(wlan_handle);
	wlan_handle = nullptr;
	const QUuid uuid(interface_id);
	const GUID guid = uuid;
	DWORD scan_err = ERROR_SUCCESS;
	DWORD streaming_err = ERROR_SUCCESS;
	if(scan_disabled)
		scan_err = SetInterfaceBool(handle, &guid, wlan_intf_opcode_background_scan_enabled, TRUE);
	if(streaming_enabled)
		streaming_err = SetInterfaceBool(handle, &guid, wlan_intf_opcode_media_streaming_mode, FALSE);
	const DWORD close_err = WlanCloseHandle(handle, nullptr);
	scan_disabled = false;
	streaming_enabled = false;
	settings->SetWifiStreamingPendingRestore(QString());
	// A failure here is expected when the Wi-Fi disconnected during the session: Windows
	// already undid both on disconnect
	CHIAKI_LOGI(log, "[wifi] streaming_mode=restored interface=\"%s\" background_scan_on_error=%lu"
			" media_streaming_off_error=%lu close_error=%lu",
			interface_name.toUtf8().constData(), scan_err, streaming_err, close_err);
#endif
}

void WifiStreamingMode::RestoreAfterUncleanExit(Settings *settings)
{
	const QString pending = settings->GetWifiStreamingPendingRestore();
	if(pending.isEmpty())
		return;
	settings->SetWifiStreamingPendingRestore(QString());
#ifdef Q_OS_WIN
	DWORD negotiated_version = 0;
	HANDLE handle = nullptr;
	DWORD err = WlanOpenHandle(2, nullptr, &negotiated_version, &handle);
	if(err != ERROR_SUCCESS)
	{
		unclean_exit_note = QStringLiteral("previous_session=not_restored cleanup=skipped open_error=%1").arg(err);
		return;
	}
	const QUuid uuid(pending);
	const GUID guid = uuid;
	// Windows drops the requests of a client that is gone; withdrawing them again from
	// here does no harm if it already did
	const DWORD scan_err = SetInterfaceBool(handle, &guid, wlan_intf_opcode_background_scan_enabled, TRUE);
	const DWORD streaming_err = SetInterfaceBool(handle, &guid, wlan_intf_opcode_media_streaming_mode, FALSE);
	const int scan_now = QueryInterfaceBool(handle, &guid, wlan_intf_opcode_background_scan_enabled);
	const int streaming_now = QueryInterfaceBool(handle, &guid, wlan_intf_opcode_media_streaming_mode);
	WlanCloseHandle(handle, nullptr);
	unclean_exit_note = QStringLiteral("previous_session=not_restored cleanup=done background_scan_on_error=%1"
			" media_streaming_off_error=%2 now_background_scan=%3 now_media_streaming=%4")
		.arg(scan_err).arg(streaming_err).arg(scan_now).arg(streaming_now);
#endif
}
