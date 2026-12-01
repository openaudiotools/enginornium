//
// midioutputs.h
//
// MIDI output ports for the router: TRS Out (uart0) and the USB cables of the
// connected USB MIDI device. Core 0 only, like all I/O.
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_midioutputs_h
#define _enginornium_midioutputs_h

#include <circle/serial.h>
#include <circle/types.h>
#include "midirouter.h"
#include "usbmidiport.h"

/// \brief CSerialDevice with the buffer getters public: the main loop checks
///	   for MIDI with IRQs masked before it sleeps, and the outputs only
///	   write messages that fit whole
class CMIDISerialDevice : public CSerialDevice
{
public:
	using CSerialDevice::CSerialDevice;
	using CSerialDevice::AvailableForRead;
	using CSerialDevice::AvailableForWrite;
};

/// \brief TRS: each message goes into the UART's transmit buffer (2 KB, about
///	   0.65 s of MIDI) if it fits whole, or is dropped, with running status
///	   (a repeated channel status byte is left out). USB: messages are
///	   collected and sent by Flush(), one blocking transfer (about 1 ms) per
///	   cable that has data.
class CMIDIOutputs : public CMIDISink
{
public:
	CMIDIOutputs (CMIDISerialDevice *pSerial, CUSBMIDIPort *pUSBMIDI);

	void Send (unsigned nPort, const u8 *pData, unsigned nLength) override;

	/// \brief Send the collected USB messages; call once per main loop pass
	void Flush (void);

	/// \return Messages dropped because the output could not take them
	unsigned GetTRSDropped (void) const	{ return m_nTRSDropped; }
	unsigned GetUSBDropped (void) const	{ return m_nUSBDropped; }

private:
	void SendUSB (unsigned nCable, const u8 *pData, unsigned nLength);

private:
	static const unsigned USBBufferSize = 1024;

	CMIDISerialDevice *m_pSerial;
	CUSBMIDIPort *m_pUSBMIDI;

	u8 m_ucTRSStatus;			// running status on TRS Out, 0 if none

	u8 m_USBBuffer[USBBufferSize];		// messages for one cable
	unsigned m_nUSBLength;
	unsigned m_nUSBCable;

	unsigned m_nTRSDropped;
	unsigned m_nUSBDropped;
};

#endif
