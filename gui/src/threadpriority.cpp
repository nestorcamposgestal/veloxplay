// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "threadpriority.h"
#include "qmlmainwindow.h"

#include <chiaki/thread.h>

#include <QMap>
#include <QMutex>
#include <QThread>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <avrt.h>
#elif defined(Q_OS_MACOS)
#include <pthread.h>
#include <pthread/qos.h>
#include <cstring>
#endif

namespace
{
struct RaisedThread
{
	bool raised;
	const char *name;
#if defined(Q_OS_WIN)
	HANDLE mmcss_handle;
#elif defined(Q_OS_MACOS)
	qos_class_t previous_qos;
	int previous_relative_priority;
#endif
};

// Plain data so it needs no destructor at thread exit
thread_local RaisedThread raised_thread = {};

QMutex status_mutex;
QMap<QString, QString> status_by_thread;

void SetStatus(const char *name, const QString &status)
{
	QMutexLocker locker(&status_mutex);
	status_by_thread[QString::fromLatin1(name)] = status;
}

void AffinityCb(ChiakiThreadName name, void *)
{
	switch(name)
	{
		case CHIAKI_THREAD_NAME_TAKION:
			// Receives the stream, reassembles video frames and hands them to the decoder
			ThreadPriority::RaiseCurrentThread("takion");
			break;
		case CHIAKI_THREAD_NAME_FEEDBACK:
			// Sends controller input to the console
			ThreadPriority::RaiseCurrentThread("feedback");
			break;
		default:
			break;
	}
}

void ExitCb(void *)
{
	ThreadPriority::RevertCurrentThread();
}
}

void ThreadPriority::Install()
{
	chiaki_thread_set_exit_cb(ExitCb, nullptr);
	chiaki_thread_set_affinity_cb(AffinityCb, nullptr);
}

void ThreadPriority::RaiseCurrentThread(const char *name)
{
	if(raised_thread.raised)
		return;
#if defined(Q_OS_WIN)
	DWORD task_index = 0;
	HANDLE handle = AvSetMmThreadCharacteristicsW(L"Games", &task_index);
	if(!handle)
	{
		const DWORD error = GetLastError();
		qCWarning(chiakiGui).nospace() << "[thread-priority] thread=" << name
			<< " mmcss=Games result=failed error=" << error;
		SetStatus(name, QStringLiteral("mmcss_failed(%1)").arg(error));
		return;
	}
	raised_thread.mmcss_handle = handle;
	raised_thread.name = name;
	raised_thread.raised = true;
	qCInfo(chiakiGui).nospace() << "[thread-priority] thread=" << name
		<< " mmcss=Games result=ok task_index=" << task_index;
	SetStatus(name, QStringLiteral("mmcss_games"));
#elif defined(Q_OS_MACOS)
	qos_class_t previous_qos = QOS_CLASS_UNSPECIFIED;
	int previous_relative_priority = 0;
	pthread_get_qos_class_np(pthread_self(), &previous_qos, &previous_relative_priority);
	int r = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
	if(r != 0)
	{
		qCWarning(chiakiGui).nospace() << "[thread-priority] thread=" << name
			<< " qos=user_interactive result=failed error=" << strerror(r);
		SetStatus(name, QStringLiteral("qos_failed(%1)").arg(r));
		return;
	}
	raised_thread.previous_qos = previous_qos;
	raised_thread.previous_relative_priority = previous_relative_priority;
	raised_thread.name = name;
	raised_thread.raised = true;
	qCInfo(chiakiGui).nospace() << "[thread-priority] thread=" << name
		<< " qos=user_interactive result=ok previous_qos=0x" << Qt::hex << static_cast<unsigned int>(previous_qos);
	SetStatus(name, QStringLiteral("qos_user_interactive"));
#else
	Q_UNUSED(name);
#endif
}

void ThreadPriority::RevertCurrentThread()
{
	if(!raised_thread.raised)
		return;
	raised_thread.raised = false;
#if defined(Q_OS_WIN)
	HANDLE handle = raised_thread.mmcss_handle;
	raised_thread.mmcss_handle = nullptr;
	if(AvRevertMmThreadCharacteristics(handle))
		qCInfo(chiakiGui).nospace() << "[thread-priority] thread=" << raised_thread.name << " mmcss=reverted";
	else
		qCWarning(chiakiGui).nospace() << "[thread-priority] thread=" << raised_thread.name
			<< " mmcss=revert_failed error=" << GetLastError();
#elif defined(Q_OS_MACOS)
	qos_class_t qos = raised_thread.previous_qos;
	int relative_priority = raised_thread.previous_relative_priority;
	if(qos == QOS_CLASS_UNSPECIFIED)
	{
		qos = QOS_CLASS_DEFAULT;
		relative_priority = 0;
	}
	int r = pthread_set_qos_class_self_np(qos, relative_priority);
	if(r == 0)
		qCInfo(chiakiGui).nospace() << "[thread-priority] thread=" << raised_thread.name << " qos=reverted";
	else
		qCWarning(chiakiGui).nospace() << "[thread-priority] thread=" << raised_thread.name
			<< " qos=revert_failed error=" << strerror(r);
#endif
	SetStatus(raised_thread.name, QStringLiteral("reverted"));
	raised_thread.name = nullptr;
}

void ThreadPriority::LogSummary()
{
	QString summary;
	{
		QMutexLocker locker(&status_mutex);
		for(auto it = status_by_thread.constBegin(); it != status_by_thread.constEnd(); ++it)
			summary += QStringLiteral(" %1=%2").arg(it.key(), it.value());
	}
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
	qCInfo(chiakiGui).nospace() << "[thread-priority] summary" << (summary.isEmpty() ? QStringLiteral(" none") : summary);
#else
	qCInfo(chiakiGui).nospace() << "[thread-priority] summary unsupported_platform";
#endif
}

void ThreadPriority::AttachToQThread(QThread *thread, const char *name)
{
	// started and finished are emitted from inside the thread, so a direct
	// connection runs these on it
	QObject::connect(thread, &QThread::started, thread, [name]() {
		ThreadPriority::RaiseCurrentThread(name);
	}, Qt::DirectConnection);
	QObject::connect(thread, &QThread::finished, thread, []() {
		ThreadPriority::RevertCurrentThread();
	}, Qt::DirectConnection);
}
