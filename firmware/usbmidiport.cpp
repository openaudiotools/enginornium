//
// usbmidiport.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "usbmidiport.h"
#include <circle/devicenameservice.h>
#include <circle/synchronize.h>
#include <circle/logger.h>
#include <assert.h>

LOGMODULE ("usbmidi");

CUSBMIDIPort::CUSBMIDIPort (CUSBHCIDevice *pUSBHCI)
:	m_pUSBHCI (pUSBHCI),
	m_pDevice (nullptr),
	m_nInPtr (0),
	m_nOutPtr (0),
	m_nOverruns (0)
{
	assert (m_pUSBHCI != nullptr);
}

CUSBMIDIPort::~CUSBMIDIPort (void)
{
}

boolean CUSBMIDIPort::Update (void)
{
	boolean bChanged = FALSE;

	if (m_pUSBHCI->UpdatePlugAndPlay ())
	{
		bChanged = TRUE;	// something on the bus changed
	}

	if (m_pDevice == nullptr)
	{
		CUSBMIDIDevice *pDevice =
			(CUSBMIDIDevice *) CDeviceNameService::Get ()->GetDevice ("umidi1", FALSE);
		if (pDevice != nullptr)
		{
			pDevice->RegisterRemovedHandler (DeviceRemovedHandler, this);
			pDevice->RegisterPacketHandler (PacketHandler, this);
			m_pDevice = pDevice;

			LOGNOTE ("USB MIDI device connected");

			return TRUE;
		}
	}

	return bChanged;
}

boolean CUSBMIDIPort::Read (TPacket *pPacket)
{
	unsigned nOutPtr = m_nOutPtr;
	if (nOutPtr == m_nInPtr)
	{
		return FALSE;
	}

	DataMemBarrier ();		// read the entry after seeing the index

	*pPacket = m_Ring[nOutPtr];

	DataMemBarrier ();		// finish reading before freeing the entry

	m_nOutPtr = (nOutPtr + 1) & (RingSize - 1);

	return TRUE;
}

boolean CUSBMIDIPort::Send (unsigned nCable, const u8 *pData, unsigned nLength)
{
	CUSBMIDIDevice *pDevice = m_pDevice;
	if (pDevice == nullptr || nLength == 0)
	{
		return FALSE;
	}

	return pDevice->SendPlainMIDI (nCable, pData, nLength);
}

void CUSBMIDIPort::PacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength,
				  unsigned nDevice, void *pParam)
{
	// Interrupt context: copy and leave
	CUSBMIDIPort *pThis = (CUSBMIDIPort *) pParam;
	assert (pThis != nullptr);

	if (nDevice != 1 || nLength == 0 || nLength > 3)
	{
		return;
	}

	unsigned nInPtr = pThis->m_nInPtr;
	unsigned nNext = (nInPtr + 1) & (RingSize - 1);
	if (nNext == pThis->m_nOutPtr)
	{
		pThis->m_nOverruns++;

		return;
	}

	TPacket &rEntry = pThis->m_Ring[nInPtr];
	rEntry.ucCable = (u8) nCable;
	rEntry.nLength = (u8) nLength;
	for (unsigned i = 0; i < nLength; i++)
	{
		rEntry.Data[i] = pPacket[i];
	}

	DataMemBarrier ();		// entry complete before it is published

	pThis->m_nInPtr = nNext;
}

void CUSBMIDIPort::DeviceRemovedHandler (CDevice *pDevice, void *pContext)
{
	CUSBMIDIPort *pThis = (CUSBMIDIPort *) pContext;
	assert (pThis != nullptr);

	if (pThis->m_pDevice == pDevice)
	{
		pThis->m_pDevice = nullptr;

		LOGNOTE ("USB MIDI device disconnected");
	}
}
