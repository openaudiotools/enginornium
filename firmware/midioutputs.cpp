//
// midioutputs.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "midioutputs.h"
#include <circle/util.h>
#include <assert.h>

CMIDIOutputs::CMIDIOutputs (CMIDISerialDevice *pSerial, CUSBMIDIPort *pUSBMIDI)
:	m_pSerial (pSerial),
	m_pUSBMIDI (pUSBMIDI),
	m_ucTRSStatus (0),
	m_nUSBLength (0),
	m_nUSBCable (0),
	m_nTRSDropped (0),
	m_nUSBDropped (0)
{
	assert (m_pSerial != nullptr);
	assert (m_pUSBMIDI != nullptr);
}

void CMIDIOutputs::Send (unsigned nPort, const u8 *pData, unsigned nLength)
{
	assert (pData != nullptr);
	assert (nLength > 0);

	if (CMIDIRouter::IsUSBPort (nPort))
	{
		SendUSB (CMIDIRouter::USBCable (nPort), pData, nLength);

		return;
	}

	assert (nPort == CMIDIRouter::PortTRS);

	// Running status: leave out a channel status byte that repeats the
	// previous one. Real-time bytes do not change it, system common and
	// SysEx cancel it.
	u8 ucStatus = pData[0];
	boolean bSkipStatus = ucStatus < 0xF0 && ucStatus == m_ucTRSStatus;
	if (bSkipStatus)
	{
		pData++;
		nLength--;
	}

	// Whole or not at all: a partial message would corrupt the stream
	if (m_pSerial->AvailableForWrite () < nLength)
	{
		m_nTRSDropped++;

		return;
	}

	if (nLength > 0)
	{
		m_pSerial->Write (pData, nLength);
	}

	if (ucStatus < 0xF0)
	{
		m_ucTRSStatus = ucStatus;
	}
	else if (ucStatus < 0xF8)
	{
		m_ucTRSStatus = 0;
	}
}

void CMIDIOutputs::SendUSB (unsigned nCable, const u8 *pData, unsigned nLength)
{
	if (!m_pUSBMIDI->IsConnected ())
	{
		return;			// no device, no destination
	}

	if (   m_nUSBLength + nLength > USBBufferSize
	    || (m_nUSBLength > 0 && nCable != m_nUSBCable))
	{
		Flush ();
	}

	if (nLength > USBBufferSize)
	{
		// Long SysEx: its own transfer
		if (!m_pUSBMIDI->Send (nCable, pData, nLength))
		{
			m_nUSBDropped++;
		}

		return;
	}

	memcpy (&m_USBBuffer[m_nUSBLength], pData, nLength);
	m_nUSBLength += nLength;
	m_nUSBCable = nCable;
}

void CMIDIOutputs::Flush (void)
{
	if (m_nUSBLength == 0)
	{
		return;
	}

	// One blocking USB transfer (about 1 ms) for all collected messages.
	// The device may have gone since they were collected.
	if (!m_pUSBMIDI->Send (m_nUSBCable, m_USBBuffer, m_nUSBLength))
	{
		m_nUSBDropped++;
	}

	m_nUSBLength = 0;
}
