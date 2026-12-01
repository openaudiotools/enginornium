//
// sdlog.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "sdlog.h"
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/string.h>
#include <circle/util.h>

LOGMODULE ("sdlog");

static const unsigned MaxFiles = 9999;

CSDLog::CSDLog (void)
:	m_bOpen (FALSE),
	m_nInPtr (0),
	m_nOutPtr (0),
	m_nDroppedLines (0),
	m_nLastFlushTicks (0),
	m_nWriteErrors (0)
{
	m_FileName[0] = '\0';
}

CSDLog::~CSDLog (void)
{
	if (m_bOpen)
	{
		Flush ();
		f_close (&m_File);
		m_bOpen = FALSE;
	}
}

boolean CSDLog::Initialize (const char *pDrive, const char *pDirectory)
{
	if (f_mount (&m_FileSystem, pDrive, 1) != FR_OK)
	{
		LOGWARN ("Cannot mount %s", pDrive);

		return FALSE;
	}

	FRESULT Result = f_mkdir (pDirectory);
	if (Result != FR_OK && Result != FR_EXIST)
	{
		LOGWARN ("Cannot create %s (%d)", pDirectory, Result);

		return FALSE;
	}

	// New file per boot: the first free NNNN.log
	for (unsigned i = 1; i <= MaxFiles; i++)
	{
		CString Name;
		Name.Format ("%s/%04u.log", pDirectory, i);

		Result = f_open (&m_File, Name, FA_WRITE | FA_CREATE_NEW);
		if (Result == FR_EXIST)
		{
			continue;
		}

		if (Result != FR_OK)
		{
			LOGWARN ("Cannot create %s (%d)", (const char *) Name, Result);

			return FALSE;
		}

		strncpy (m_FileName, Name, sizeof m_FileName - 1);
		m_FileName[sizeof m_FileName - 1] = '\0';
		m_bOpen = TRUE;
		m_nLastFlushTicks = CTimer::Get ()->GetTicks ();

		LOGNOTE ("Logging to %s", m_FileName);

		return TRUE;
	}

	LOGWARN ("%s is full (%u files)", pDirectory, MaxFiles);

	return FALSE;
}

void CSDLog::Write (const char *pFormat, ...)
{
	va_list Args;
	va_start (Args, pFormat);
	WriteV (pFormat, Args);
	va_end (Args);
}

void CSDLog::WriteV (const char *pFormat, va_list Args)
{
	if (!m_bOpen)
	{
		return;
	}

	u64 nMicros = CTimer::GetClockTicks64 ();

	CString Message;
	Message.FormatV (pFormat, Args);

	CString Line;
	Line.Format ("%5u.%06u %s\n", (unsigned) (nMicros / 1000000),
		     (unsigned) (nMicros % 1000000), (const char *) Message);

	if (m_nDroppedLines > 0)
	{
		CString Note;
		Note.Format ("%5u.%06u (%u lines dropped, buffer full)\n",
			     (unsigned) (nMicros / 1000000), (unsigned) (nMicros % 1000000),
			     m_nDroppedLines);

		unsigned nFree = BufferSize - 1 - ((m_nInPtr - m_nOutPtr) & (BufferSize - 1));
		if (Note.GetLength () > nFree)
		{
			m_nDroppedLines++;

			return;
		}

		Append (Note, Note.GetLength ());
		m_nDroppedLines = 0;
	}

	unsigned nFree = BufferSize - 1 - ((m_nInPtr - m_nOutPtr) & (BufferSize - 1));
	if (Line.GetLength () > nFree)
	{
		m_nDroppedLines++;

		return;
	}

	Append (Line, Line.GetLength ());
}

void CSDLog::Append (const char *pText, unsigned nLength)
{
	while (nLength-- > 0)
	{
		m_Buffer[m_nInPtr] = *pText++;
		m_nInPtr = (m_nInPtr + 1) & (BufferSize - 1);
	}
}

void CSDLog::Service (void)
{
	if (!m_bOpen)
	{
		return;
	}

	CopyLoggerEvents ();

	unsigned nPending = (m_nInPtr - m_nOutPtr) & (BufferSize - 1);
	if (nPending == 0)
	{
		return;
	}

	if (   nPending >= FlushThreshold
	    || CTimer::Get ()->GetTicks () - m_nLastFlushTicks >= MSEC2HZ (FlushIntervalMs))
	{
		Flush ();
	}
}

void CSDLog::Flush (void)
{
	if (!m_bOpen)
	{
		return;
	}

	m_nLastFlushTicks = CTimer::Get ()->GetTicks ();

	// Up to two pieces: up to the end of the ring buffer, then from its start
	while (m_nOutPtr != m_nInPtr)
	{
		unsigned nEnd = m_nInPtr > m_nOutPtr ? m_nInPtr : BufferSize;
		unsigned nCount = nEnd - m_nOutPtr;

		UINT nWritten = 0;
		if (   f_write (&m_File, &m_Buffer[m_nOutPtr], nCount, &nWritten) != FR_OK
		    || nWritten != nCount)
		{
			// Disk full or card error: stop logging rather than retry
			// every loop
			m_nWriteErrors++;
			f_close (&m_File);
			m_bOpen = FALSE;

			return;
		}

		m_nOutPtr = (m_nOutPtr + nCount) & (BufferSize - 1);
	}

	// Commit the directory entry, so pulling the power loses at most one
	// flush interval
	f_sync (&m_File);
}

void CSDLog::CopyLoggerEvents (void)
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
