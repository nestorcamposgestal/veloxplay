// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_THREADPRIORITY_H
#define CHIAKI_THREADPRIORITY_H

class QThread;

/**
 * Raises the scheduling priority of the threads that carry the stream (network receive,
 * input sending, decoding, rendering and presenting) and undoes it when each thread ends.
 *
 * Windows: MMCSS task "Games" (AvSetMmThreadCharacteristicsW / AvRevertMmThreadCharacteristics).
 * macOS: QOS_CLASS_USER_INTERACTIVE, restoring the thread's previous QoS class.
 * Other systems: nothing.
 */
namespace ThreadPriority
{
	/// Register the callbacks with chiaki-lib. Call once at startup, before any session starts.
	void Install();

	/// Raise the calling thread. Does nothing if it is already raised.
	void RaiseCurrentThread(const char *name);

	/// Undo RaiseCurrentThread on the calling thread, if it raised anything.
	void RevertCurrentThread();

	/// Raise a QThread from inside it when it starts and revert when it finishes.
	/// Call before QThread::start().
	void AttachToQThread(QThread *thread, const char *name);

	/// Log the current state of every thread raised so far. The app-wide threads start
	/// before any session log exists, so each session repeats it in its own log.
	void LogSummary();
}

#endif // CHIAKI_THREADPRIORITY_H
