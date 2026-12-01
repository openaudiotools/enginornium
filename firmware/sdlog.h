//
// sdlog.h
//
// Event log output: a file on the SD card
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_sdlog_h
#define _enginornium_sdlog_h

#include "eventlog.h"
#include <fatfs/ff.h>
#include <circle/types.h>

/// \brief New file per boot (<dir>/NNNN.log), written at most every
///	   FlushIntervalMs or when FlushThreshold bytes are pending
///
/// An SD write blocks the core 0 loop for a few milliseconds (longer if the
/// card stalls); MIDI bytes wait in the UART buffer meanwhile, and a long
/// stall can make audio drop out. Fine for bring-up only.
class CSDLog : public CLogSink
{
public:
	static const unsigned FlushThreshold = 4096;
	static const unsigned FlushIntervalMs = 2000;

public:
	CSDLog (void);
	~CSDLog (void);

	/// \param pDrive FatFs drive, e.g. "SD:"
	/// \param pDirectory Directory for the log files, e.g. "SD:/logs"
	/// \return FALSE if the drive cannot be mounted or no file can be created
	boolean Initialize (const char *pDrive, const char *pDirectory);

	boolean IsEnabled (void) const		{ return m_bOpen; }
	const char *GetFileName (void) const	{ return m_FileName; }

	void AddLine (const char *pLine, unsigned nLength);
	void Service (void);

	/// \brief Write everything pending now
	void Flush (void);

private:
	FATFS m_FileSystem;
	FIL m_File;
	boolean m_bOpen;
	char m_FileName[32];

	CLogBuffer m_Buffer;
	unsigned m_nLastFlushTicks;
};

#endif
