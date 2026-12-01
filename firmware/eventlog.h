//
// eventlog.h
//
// Bring-up event log: timestamped text lines (plus Circle's own log
// messages), handed to one or more outputs (SD card, network)
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_eventlog_h
#define _enginornium_eventlog_h

#include <circle/types.h>
#include <stdarg.h>

/// \brief Ring buffer of text lines. When it is full, new lines are dropped,
///	   and a "(N lines dropped)" note goes in before the next line that fits.
class CLogBuffer
{
public:
	static const unsigned Size = 32 * 1024;		// power of 2

public:
	CLogBuffer (void);

	/// \param pLine One line including its '\n'
	void AddLine (const char *pLine, unsigned nLength);

	unsigned GetPending (void) const;

	/// \return Start of the pending text up to the end of the ring buffer
	const char *GetBlock (unsigned *pLength) const;

	/// \brief Copy whole lines, at most nMax bytes (a single longer line is cut)
	/// \return Bytes copied, 0 if nothing is pending
	unsigned CopyLines (char *pBuffer, unsigned nMax) const;

	void Consume (unsigned nLength);

private:
	unsigned GetFree (void) const;
	void Append (const char *pText, unsigned nLength);

private:
	char m_Buffer[Size];
	unsigned m_nInPtr;
	unsigned m_nOutPtr;
	unsigned m_nDroppedLines;
};

/// \brief An output of the event log
class CLogSink
{
public:
	virtual ~CLogSink (void) {}

	/// \return FALSE if the output is not available (lines are ignored)
	virtual boolean IsEnabled (void) const = 0;

	/// \param pLine One line including its '\n'
	virtual void AddLine (const char *pLine, unsigned nLength) = 0;

	/// \brief Write or send pending lines when due; called from the main loop
	virtual void Service (void) = 0;
};

/// \brief Front end: formats lines, copies Circle's log messages once, and
///	   hands both to every enabled output
///
/// Core 0 main loop only.
class CEventLog
{
public:
	static const unsigned MaxSinks = 2;

public:
	CEventLog (void);

	void AddSink (CLogSink *pSink);

	/// \return TRUE if at least one output is enabled
	boolean IsEnabled (void) const;

	/// \brief One line, prefixed with seconds since boot
	void Write (const char *pFormat, ...);
	void WriteV (const char *pFormat, va_list Args);

	/// \brief Copy new Circle log messages, then service the outputs
	void Service (void);

private:
	void CopyLoggerEvents (void);

private:
	CLogSink *m_pSink[MaxSinks];
	unsigned m_nSinks;
};

#endif
