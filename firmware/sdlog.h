//
// sdlog.h
//
// Event log on the SD card for bring-up (uart0 is MIDI, so there is no
// serial console)
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_sdlog_h
#define _enginornium_sdlog_h

#include <fatfs/ff.h>
#include <circle/types.h>
#include <stdarg.h>

/// \brief Timestamped text lines, buffered in RAM, written to a new file per
///	   boot (<dir>/NNNN.log). Circle's own log messages are copied in too.
///
/// Write() only appends to the RAM buffer. Service() does the SD writes, at
/// most every FlushIntervalMs or when FlushThreshold bytes are pending. An SD
/// write blocks the core 0 loop for a few milliseconds (longer if the card
/// stalls); MIDI bytes wait in the UART buffer meanwhile, and a long stall
/// can make audio drop out. Fine for bring-up; a later design should keep SD
/// writes off the MIDI and audio path.
///
/// Core 0 main loop only: not safe to call from interrupts or other cores.
class CSDLog
{
public:
	static const unsigned BufferSize = 64 * 1024;
	static const unsigned FlushThreshold = 4096;
	static const unsigned FlushIntervalMs = 2000;

public:
	CSDLog (void);
	~CSDLog (void);

	/// \param pDrive FatFs drive, e.g. "SD:"
	/// \param pDirectory Directory for the log files, e.g. "SD:/logs"
	/// \return FALSE if the drive cannot be mounted or no file can be created
	boolean Initialize (const char *pDrive, const char *pDirectory);

	boolean IsOpen (void) const		{ return m_bOpen; }
	const char *GetFileName (void) const	{ return m_FileName; }

	/// \brief Append one line, prefixed with seconds since boot
	void Write (const char *pFormat, ...);
	void WriteV (const char *pFormat, va_list Args);

	/// \brief Copy new Circle log messages, write to SD when due
	void Service (void);

	/// \brief Write everything pending now
	void Flush (void);

private:
	void Append (const char *pText, unsigned nLength);
	void CopyLoggerEvents (void);

private:
	FATFS m_FileSystem;
	FIL m_File;
	boolean m_bOpen;
	char m_FileName[32];

	char m_Buffer[BufferSize];
	unsigned m_nInPtr;
	unsigned m_nOutPtr;
	unsigned m_nDroppedLines;	// lines lost because the buffer was full

	unsigned m_nLastFlushTicks;
	unsigned m_nWriteErrors;
};

#endif
