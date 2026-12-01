//
// midiparser.h
//
// Byte stream to MIDI 1.0 message parser (running status, interleaved
// real-time messages, SysEx)
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_midiparser_h
#define _enginornium_midiparser_h

#include <circle/types.h>

struct TMIDIMessage
{
	u8 ucStatus;		// status byte (running status already applied)
	u8 ucData[2];		// data bytes, 0 if unused
	unsigned nLength;	// 1..3 bytes including status; SysEx: total bytes incl. F0/F7
	boolean bSysExAborted;	// SysEx ended by a status byte other than F7
	const u8 *pSysEx;	// SysEx bytes F0..F7 (nLength of them), valid until the
				// next Parse(); nullptr if no buffer is set, the
				// buffer overflowed, or this is not a SysEx message
};

/// \brief Feed received bytes one at a time; complete messages come out
///
/// Real-time bytes (F8..FF) come out as one-byte messages as soon as they
/// arrive, even in the middle of another message, and leave the parser's
/// state alone. SysEx data is only counted, unless a buffer is set with
/// SetSysExBuffer().
class CMIDIParser
{
public:
	CMIDIParser (void);

	/// \brief Keep the bytes of each SysEx message in pBuffer (F0 and F7
	///	   included); longer messages come out with pSysEx = nullptr
	void SetSysExBuffer (u8 *pBuffer, unsigned nSize);

	/// \brief Forget running status and any partial message (after a UART error)
	void Reset (void);

	/// \return TRUE if pMessage holds a complete message
	boolean Parse (u8 ucByte, TMIDIMessage *pMessage);

	/// \return Data bytes thrown away because no status was active
	unsigned GetStrayBytes (void) const	{ return m_nStrayBytes; }

	/// \return Number of data bytes after a status byte (0..2), or -1 for SysEx
	static int GetDataLength (u8 ucStatus);

private:
	boolean HandleStatus (u8 ucByte, TMIDIMessage *pMessage);
	static void SetMessage (TMIDIMessage *pMessage, u8 ucStatus, unsigned nLength);
	void StoreSysEx (u8 ucByte);

private:
	u8 m_ucStatus;		// running status, 0 if none
	u8 m_ucPending;		// status of the message being collected
	u8 m_ucData[2];
	unsigned m_nDataCount;
	int m_nDataNeeded;

	boolean m_bInSysEx;
	unsigned m_nSysExLength;

	u8 *m_pSysExBuffer;	// nullptr: SysEx is only counted
	unsigned m_nSysExSize;

	unsigned m_nStrayBytes;
};

#endif
