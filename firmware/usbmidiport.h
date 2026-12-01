//
// usbmidiport.h
//
// USB MIDI host port: one class-compliant USB MIDI device ("umidi1") on the
// Pi's USB host, plugged in or out at any time
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_usbmidiport_h
#define _enginornium_usbmidiport_h

#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbmidi.h>
#include <circle/device.h>
#include <circle/types.h>

/// \brief Receives USB MIDI packets into a lock-free ring buffer (written by
///	   the USB completion interrupt, read by the core 0 main loop) and
///	   sends plain MIDI bytes
///
/// Core 0 only, like all I/O. Only the first USB MIDI device is used.
class CUSBMIDIPort
{
public:
	struct TPacket
	{
		u8 ucCable;		// 0..15
		u8 nLength;		// 1..3
		u8 Data[3];
	};

public:
	CUSBMIDIPort (CUSBHCIDevice *pUSBHCI);
	~CUSBMIDIPort (void);

	/// \brief Handle plug and play; call often from the main loop
	/// \return TRUE if a device was connected or disconnected
	/// \note Enumerating a new device blocks for a while (hundreds of ms)
	boolean Update (void);

	boolean IsConnected (void) const	{ return m_pDevice != nullptr; }

	/// \return TRUE if a packet was returned
	boolean Read (TPacket *pPacket);

	/// \return TRUE if packets are waiting (safe to call with IRQs masked)
	boolean HasData (void) const		{ return m_nInPtr != m_nOutPtr; }

	/// \brief Send plain MIDI messages (complete, no running status needed)
	/// \note Blocks until the USB transfer is done (about 1 ms)
	boolean Send (unsigned nCable, const u8 *pData, unsigned nLength);

	/// \return Packets lost because the ring buffer was full
	unsigned GetOverruns (void) const	{ return m_nOverruns; }

private:
	static void PacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength,
				   unsigned nDevice, void *pParam);
	static void DeviceRemovedHandler (CDevice *pDevice, void *pContext);

private:
	static const unsigned RingSize = 512;	// packets, power of 2

	CUSBHCIDevice *m_pUSBHCI;
	CUSBMIDIDevice * volatile m_pDevice;

	TPacket m_Ring[RingSize];
	volatile unsigned m_nInPtr;	// written by the interrupt only
	volatile unsigned m_nOutPtr;	// written by the main loop only
	volatile unsigned m_nOverruns;
};

#endif
