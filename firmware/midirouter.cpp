//
// midirouter.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "midirouter.h"
#include <assert.h>

CMIDIRouter::CMIDIRouter (CMIDISink *pSink)
:	m_pSink (pSink),
	m_nSysExDropped (0)
{
	assert (m_pSink != nullptr);
	static_assert (MIDI_PORTS <= 32, "destination masks are 32 bits");

	ClearRoutes ();

	for (unsigned i = 0; i < Ports; i++)
	{
		m_Parser[i].SetSysExBuffer (m_SysEx[i], MIDI_SYSEX_MAX);
	}
}

void CMIDIRouter::ClearRoutes (void)
{
	for (unsigned i = 0; i < Ports; i++)
	{
		m_DestinationMask[i] = 0;
	}
}

void CMIDIRouter::AddRoute (unsigned nSource, unsigned nDestination)
{
	assert (nSource < Ports);
	assert (nDestination < Ports);

	m_DestinationMask[nSource] |= 1U << nDestination;
}

boolean CMIDIRouter::Process (unsigned nSource, u8 ucByte, TMIDIMessage *pMessage)
{
	assert (nSource < Ports);
	assert (pMessage != nullptr);

	if (!m_Parser[nSource].Parse (ucByte, pMessage))
	{
		return FALSE;
	}

	Route (nSource, *pMessage);

	return TRUE;
}

void CMIDIRouter::ResetSource (unsigned nSource)
{
	assert (nSource < Ports);

	m_Parser[nSource].Reset ();
}

void CMIDIRouter::Route (unsigned nSource, const TMIDIMessage &rMessage)
{
	u32 nMask = m_DestinationMask[nSource];
	if (nMask == 0)
	{
		return;
	}

	const u8 *pData;
	u8 Bytes[3];

	if (rMessage.ucStatus == 0xF0)
	{
		if (rMessage.bSysExAborted || rMessage.pSysEx == nullptr)
		{
			m_nSysExDropped++;

			return;
		}

		pData = rMessage.pSysEx;
	}
	else
	{
		Bytes[0] = rMessage.ucStatus;
		Bytes[1] = rMessage.ucData[0];
		Bytes[2] = rMessage.ucData[1];
		pData = Bytes;
	}

	for (unsigned nPort = 0; nMask != 0; nPort++, nMask >>= 1)
	{
		if (nMask & 1)
		{
			m_pSink->Send (nPort, pData, rMessage.nLength);
		}
	}
}
