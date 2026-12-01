//
// midirouter.h
//
// MIDI router: parses each source port as its own byte stream and sends every
// complete message to the destination ports of its routes. Ports are TRS
// (uart0) and USB cables 0..15. Messages leave whole, so streams from two
// sources never interleave on one output.
//
// No I/O here: the router hands messages to a CMIDISink, so it can move to
// core 1 later with a queue as the sink.
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_midirouter_h
#define _enginornium_midirouter_h

#include <circle/types.h>
#include "midiparser.h"
#include "config.h"

/// \brief Destination of routed messages
class CMIDISink
{
public:
	virtual ~CMIDISink (void) {}

	/// \param pData One complete message (no running status)
	virtual void Send (unsigned nPort, const u8 *pData, unsigned nLength) = 0;
};

class CMIDIRouter
{
public:
	static const unsigned PortTRS = MIDI_PORT_TRS;
	static const unsigned Ports = MIDI_PORTS;	// TRS + 16 USB cables

	static unsigned USBPort (unsigned nCable)	{ return MIDI_PORT_USB (nCable); }

	/// \return TRUE for a USB cable port
	static boolean IsUSBPort (unsigned nPort)	{ return nPort >= MIDI_PORT_USB (0); }
	static unsigned USBCable (unsigned nPort)	{ return nPort - MIDI_PORT_USB (0); }

public:
	CMIDIRouter (CMIDISink *pSink);

	void ClearRoutes (void);
	void AddRoute (unsigned nSource, unsigned nDestination);

	/// \brief Feed one received byte from a source port
	/// \return TRUE if pMessage holds a complete message (already routed)
	boolean Process (unsigned nSource, u8 ucByte, TMIDIMessage *pMessage);

	/// \brief Forget a partial message from a source (after a UART error)
	void ResetSource (unsigned nSource);

	/// \return SysEx messages not routed: aborted, or longer than MIDI_SYSEX_MAX
	unsigned GetSysExDropped (void) const	{ return m_nSysExDropped; }

private:
	void Route (unsigned nSource, const TMIDIMessage &rMessage);

private:
	CMIDISink *m_pSink;

	u32 m_DestinationMask[Ports];		// bit n = destination port n

	CMIDIParser m_Parser[Ports];		// one stream per source
	u8 m_SysEx[Ports][MIDI_SYSEX_MAX];

	unsigned m_nSysExDropped;
};

#endif
