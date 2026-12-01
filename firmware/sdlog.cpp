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
	m_nLastFlushTicks (0)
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

void CSDLog::AddLine (const char *pLine, unsigned nLength)
{
	if (m_bOpen)
	{
		m_Buffer.AddLine (pLine, nLength);
	}
}

void CSDLog::Service (void)
{
	if (!m_bOpen)
	{
		return;
	}

	unsigned nPending = m_Buffer.GetPending ();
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
	while (m_Buffer.GetPending () > 0)
	{
		unsigned nCount;
		const char *pBlock = m_Buffer.GetBlock (&nCount);

		UINT nWritten = 0;
		if (   f_write (&m_File, pBlock, nCount, &nWritten) != FR_OK
		    || nWritten != nCount)
		{
			// Disk full or card error: stop logging rather than retry
			// every loop
			f_close (&m_File);
			m_bOpen = FALSE;

			return;
		}

		m_Buffer.Consume (nCount);
	}

	// Commit the directory entry, so pulling the power loses at most one
	// flush interval
	f_sync (&m_File);
}
