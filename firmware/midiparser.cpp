//
// midiparser.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "midiparser.h"

CMIDIParser::CMIDIParser (void)
:	m_pSysExBuffer (nullptr),
	m_nSysExSize (0),
	m_nStrayBytes (0)
{
	Reset ();
}

void CMIDIParser::SetSysExBuffer (u8 *pBuffer, unsigned nSize)
{
	m_pSysExBuffer = pBuffer;
	m_nSysExSize = pBuffer != nullptr ? nSize : 0;
}

void CMIDIParser::Reset (void)
{
	m_ucStatus = 0;
	m_ucPending = 0;
	m_ucData[0] = 0;
	m_ucData[1] = 0;
	m_nDataCount = 0;
	m_nDataNeeded = 0;
	m_bInSysEx = FALSE;
	m_nSysExLength = 0;
}

int CMIDIParser::GetDataLength (u8 ucStatus)
{
	if (ucStatus < 0xF0)
	{
		switch (ucStatus & 0xF0)
		{
		case 0xC0:		// program change
		case 0xD0:		// channel pressure
			return 1;

		default:		// note off/on, poly pressure, CC, pitch bend
			return 2;
		}
	}

	switch (ucStatus)
	{
	case 0xF0:	return -1;	// SysEx
	case 0xF1:	return 1;	// MTC quarter frame
	case 0xF2:	return 2;	// song position
	case 0xF3:	return 1;	// song select
	default:	return 0;	// F6 tune request, F7, real-time, undefined
	}
}

boolean CMIDIParser::Parse (u8 ucByte, TMIDIMessage *pMessage)
{
	// Real-time: complete on its own, may appear anywhere
	if (ucByte >= 0xF8)
	{
		SetMessage (pMessage, ucByte, 1);

		return TRUE;
	}

	if (m_bInSysEx)
	{
		if (ucByte < 0x80)
		{
			StoreSysEx (ucByte);
			m_nSysExLength++;

			return FALSE;
		}

		// F7, or any other status byte, ends the SysEx
		m_bInSysEx = FALSE;

		// Length includes F7, but not the status byte that aborted it
		if (ucByte == 0xF7)
		{
			StoreSysEx (ucByte);
			m_nSysExLength++;
		}

		SetMessage (pMessage, 0xF0, m_nSysExLength);
		pMessage->bSysExAborted = ucByte != 0xF7;
		if (m_pSysExBuffer != nullptr && m_nSysExLength <= m_nSysExSize)
		{
			pMessage->pSysEx = m_pSysExBuffer;
		}

		if (ucByte != 0xF7)
		{
			// The new status byte starts its own message. If that message
			// is a single byte (F4..F6) it is not reported; the thru path
			// has passed it on regardless.
			TMIDIMessage Ignored;
			HandleStatus (ucByte, &Ignored);
		}

		return TRUE;
	}

	if (ucByte >= 0x80)
	{
		return HandleStatus (ucByte, pMessage);
	}

	// Data byte
	if (m_nDataNeeded == 0)
	{
		if (m_ucStatus == 0)
		{
			m_nStrayBytes++;

			return FALSE;
		}

		// Running status
		m_ucPending = m_ucStatus;
		m_nDataNeeded = GetDataLength (m_ucStatus);
		m_nDataCount = 0;
	}

	m_ucData[m_nDataCount++] = ucByte;

	if ((int) m_nDataCount < m_nDataNeeded)
	{
		return FALSE;
	}

	SetMessage (pMessage, m_ucPending, 1 + m_nDataNeeded);
	pMessage->ucData[0] = m_ucData[0];
	pMessage->ucData[1] = m_nDataNeeded > 1 ? m_ucData[1] : 0;

	m_nDataNeeded = 0;

	return TRUE;
}

boolean CMIDIParser::HandleStatus (u8 ucByte, TMIDIMessage *pMessage)
{
	int nLength = GetDataLength (ucByte);

	m_nDataNeeded = 0;
	m_nDataCount = 0;

	if (ucByte >= 0xF0)
	{
		m_ucStatus = 0;		// SysEx and system common clear running status
	}

	if (nLength < 0)
	{
		m_bInSysEx = TRUE;
		m_nSysExLength = 0;
		StoreSysEx (ucByte);
		m_nSysExLength = 1;

		return FALSE;
	}

	if (nLength == 0)
	{
		// F6, a stray F7, or an undefined status (F4, F5)
		SetMessage (pMessage, ucByte, 1);

		return TRUE;
	}

	if (ucByte < 0xF0)
	{
		m_ucStatus = ucByte;
	}

	m_ucPending = ucByte;
	m_nDataNeeded = nLength;

	return FALSE;
}

void CMIDIParser::SetMessage (TMIDIMessage *pMessage, u8 ucStatus, unsigned nLength)
{
	pMessage->ucStatus = ucStatus;
	pMessage->ucData[0] = 0;
	pMessage->ucData[1] = 0;
	pMessage->nLength = nLength;
	pMessage->bSysExAborted = FALSE;
	pMessage->pSysEx = nullptr;
}

void CMIDIParser::StoreSysEx (u8 ucByte)
{
	// m_nSysExLength is the number of bytes before this one
	if (m_nSysExLength < m_nSysExSize)
	{
		m_pSysExBuffer[m_nSysExLength] = ucByte;
	}
}
