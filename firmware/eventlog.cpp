//
// eventlog.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "eventlog.h"
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/string.h>
#include <assert.h>

// --- CLogBuffer --------------------------------------------------------------

CLogBuffer::CLogBuffer (void)
:	m_nInPtr (0),
	m_nOutPtr (0),
	m_nDroppedLines (0)
{
}

void CLogBuffer::AddLine (const char *pLine, unsigned nLength)
{
	if (m_nDroppedLines > 0)
	{
		CString Note;
		Note.Format ("(%u lines dropped, buffer full)\n", m_nDroppedLines);

		if (Note.GetLength () + nLength > GetFree ())
		{
			m_nDroppedLines++;

			return;
		}

		Append (Note, Note.GetLength ());
		m_nDroppedLines = 0;
	}

	if (nLength > GetFree ())
	{
		m_nDroppedLines++;

		return;
	}

	Append (pLine, nLength);
}

unsigned CLogBuffer::GetPending (void) const
{
	return (m_nInPtr - m_nOutPtr) & (Size - 1);
}

const char *CLogBuffer::GetBlock (unsigned *pLength) const
{
	assert (pLength != nullptr);

	unsigned nEnd = m_nInPtr >= m_nOutPtr ? m_nInPtr : Size;
	*pLength = nEnd - m_nOutPtr;

	return &m_Buffer[m_nOutPtr];
}

unsigned CLogBuffer::CopyLines (char *pBuffer, unsigned nMax) const
{
	unsigned nPending = GetPending ();
	if (nPending > nMax)
	{
		nPending = nMax;
	}

	unsigned nLastLineEnd = 0;
	for (unsigned i = 0; i < nPending; i++)
	{
		char c = m_Buffer[(m_nOutPtr + i) & (Size - 1)];
		pBuffer[i] = c;

		if (c == '\n')
		{
			nLastLineEnd = i + 1;
		}
	}

	// A line longer than nMax is sent cut rather than never
	return nLastLineEnd > 0 ? nLastLineEnd : nPending;
}

void CLogBuffer::Consume (unsigned nLength)
{
	assert (nLength <= GetPending ());

	m_nOutPtr = (m_nOutPtr + nLength) & (Size - 1);
}

unsigned CLogBuffer::GetFree (void) const
{
	return Size - 1 - GetPending ();
}

void CLogBuffer::Append (const char *pText, unsigned nLength)
{
	while (nLength-- > 0)
	{
		m_Buffer[m_nInPtr] = *pText++;
		m_nInPtr = (m_nInPtr + 1) & (Size - 1);
	}
}

// --- CEventLog ---------------------------------------------------------------

CEventLog::CEventLog (void)
:	m_nSinks (0)
{
}

void CEventLog::AddSink (CLogSink *pSink)
{
	assert (pSink != nullptr);
	assert (m_nSinks < MaxSinks);

	m_pSink[m_nSinks++] = pSink;
}

boolean CEventLog::IsEnabled (void) const
{
	for (unsigned i = 0; i < m_nSinks; i++)
	{
		if (m_pSink[i]->IsEnabled ())
		{
			return TRUE;
		}
	}

	return FALSE;
}

void CEventLog::Write (const char *pFormat, ...)
{
	va_list Args;
	va_start (Args, pFormat);
	WriteV (pFormat, Args);
	va_end (Args);
}

void CEventLog::WriteV (const char *pFormat, va_list Args)
{
	if (!IsEnabled ())
	{
		return;
	}

	u64 nMicros = CTimer::GetClockTicks64 ();

	CString Message;
	Message.FormatV (pFormat, Args);

	CString Line;
	Line.Format ("%5u.%06u %s\n", (unsigned) (nMicros / 1000000),
		     (unsigned) (nMicros % 1000000), (const char *) Message);

	for (unsigned i = 0; i < m_nSinks; i++)
	{
		if (m_pSink[i]->IsEnabled ())
		{
			m_pSink[i]->AddLine (Line, Line.GetLength ());
		}
	}
}

void CEventLog::Service (void)
{
	if (!IsEnabled ())
	{
		return;		// leave Circle's messages alone
	}

	CopyLoggerEvents ();

	for (unsigned i = 0; i < m_nSinks; i++)
	{
		if (m_pSink[i]->IsEnabled ())
		{
			m_pSink[i]->Service ();
		}
	}
}

void CEventLog::CopyLoggerEvents (void)
{
	CLogger *pLogger = CLogger::Get ();

	TLogSeverity Severity;
	char Source[LOG_MAX_SOURCE];
	char Message[LOG_MAX_MESSAGE];
	time_t Time;
	unsigned nHundredthTime;
	int nTimeZone;

	while (pLogger->ReadEvent (&Severity, Source, Message, &Time, &nHundredthTime, &nTimeZone))
	{
		static const char *Names[] = {"panic", "error", "warn", "note", "debug", "trace"};
		const char *pName = (unsigned) Severity < sizeof Names / sizeof Names[0]
				    ? Names[Severity] : "?";

		Write ("log %s %s: %s", pName, Source, Message);
	}
}
