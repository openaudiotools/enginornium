//
// kernel.h
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//
#ifndef _enginornium_kernel_h
#define _enginornium_kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/screen.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/i2cmaster.h>
#include <circle/gpiomanager.h>
#include <circle/serial.h>
#include <circle/sound/i2ssoundbasedevice.h>
#include <SDCard/emmc.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/types.h>
#include <cs4270/cs4270.h>
#include "config.h"
#include "controls.h"
#include "midiparser.h"
#include "eventlog.h"
#include "sdlog.h"
#include "usbmidiport.h"

#ifdef NET_LOG_SERVER
	#include <circle/sched/scheduler.h>
	#include <circle/net/netsubsystem.h>
	#include "netlog.h"
#endif

#if defined (OLED_DC_PIN) && defined (OLED_RESET_PIN)
	#define USE_OLED
	#include <circle/spimasterdma.h>
	#include <ssd1322/ssd1322display.h>
	#include "canvas.h"
#endif

/// \brief CSerialDevice with AvailableForRead() public, so the main loop can
///	   check for MIDI with IRQs masked before it sleeps
class CMIDISerialDevice : public CSerialDevice
{
public:
	using CSerialDevice::CSerialDevice;
	using CSerialDevice::AvailableForRead;
};

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);

	TShutdownMode Run (void);

private:
	/// \return TRUE if anything was received
	boolean ServiceMIDI (void);
	boolean ServiceUSBMIDI (void);
	void EchoUSB (unsigned nCable, const u8 *pData, unsigned nLength);
	void FlushUSBEcho (void);
	void SendUSBTestBurst (void);

	/// \param chSource 'T' (TRS), or the USB cable number as a hex digit
	void LogMIDI (const TMIDIMessage &rMessage, char chSource);
	void AddToHistory (const TMIDIMessage &rMessage, char chSource);

#ifdef USE_OLED
	void Draw (void);
	void DrawMIDI (void);
	void DrawControls (void);
#endif

private:
	enum TView
	{
		ViewMIDI,
		ViewControls
	};

	static const unsigned MIDILogSize = 64;		// history, scrolled with E1
	static const unsigned MIDIViewLines = 6;	// message lines on the MIDI view

	struct TMIDILogEntry
	{
		TMIDIMessage Message;
		char chSource;		// 'T' (TRS), the USB cable number '0'..'F', or
					// '>' for a K2 send (nLength = bytes, ucStatus = 1
					// if it failed)
	};

	static const unsigned USBSysExMax = 256;	// longer SysEx is not echoed
	static const unsigned USBEchoSize = 512;

private:
	// do not change this order
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CScreenDevice		m_Screen;	// HDMI log during bring-up (uart0 is MIDI)
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CEMMCDevice		m_EMMC;
#ifdef NET_LOG_SERVER
	CScheduler		m_Scheduler;	// Circle's network stack runs as tasks
#endif
	CUSBHCIDevice		m_USBHCI;	// plug and play
#ifdef NET_LOG_SERVER
	CNetSubSystem		m_Net;		// DHCP; on the Pi 3B+ Ethernet is on USB
#endif
	CGPIOManager		m_GPIOManager;
	CI2CMaster		m_I2CMaster;
	CCS4270			m_Codec;
	CControls		m_Controls;
	CMIDISerialDevice	m_MIDISerial;	// TRS MIDI on uart0
	CMIDIParser		m_MIDIParser;
	CEventLog		m_EventLog;
	CSDLog			m_SDLog;
#ifdef NET_LOG_SERVER
	CNetLog			m_NetLog;
#endif
	CUSBMIDIPort		m_USBMIDI;
	CMIDIParser		m_USBParser;	// one stream; cable numbers are not kept apart
#ifdef USE_OLED
	CSPIMasterDMA		m_SPIMaster;	// frames by DMA, commands polled
	CSSD1322Display		m_Display;
	CCanvas			m_Canvas;
#endif

	CI2SSoundBaseDevice	*m_pSound;

	int m_nEncoderValue[CControls::Encoders];

	TView m_View;
	boolean m_bKeyDown[CControls::Keys];	// last state, to act on presses:
						// K1 view, K2 USB test burst, K3 USB echo

	// MIDI monitor: last messages (newest at m_nMIDILogHead - 1) and counters.
	// Clock (F8) and active sensing (FE) are only counted, not logged.
	TMIDILogEntry m_MIDILog[MIDILogSize];
	unsigned m_nMIDILogHead;
	unsigned m_nMIDILogCount;
	unsigned m_nMIDIScroll;		// lines scrolled back from the newest (0 = newest)
	unsigned m_nMIDIBytes;		// TRS
	unsigned m_nUSBBytes;		// accepted cables only
	unsigned m_nUSBIgnored;		// packets on cables outside USB_MIDI_CABLE_MASK
	unsigned m_nMIDIMessages;
	unsigned m_nMIDIClocks;
	unsigned m_nMIDIErrors;		// UART overrun, framing, break, parity
	boolean m_bMIDIDirty;

	// USB bring-up: with the echo on (K3, off by default), every message
	// received over USB is echoed back over USB, collected per loop pass and
	// sent in one transfer. Off by default, because an external MIDI thru
	// back into the device makes the echo loop forever.
	boolean m_bUSBEcho;
	u8 m_USBEcho[USBEchoSize];
	unsigned m_nUSBEchoLength;
	unsigned m_nUSBEchoCable;
	u8 m_USBSysEx[USBSysExMax];
	unsigned m_nUSBSysExLength;	// 0 if no SysEx is being collected
	boolean m_bUSBSysExOverflow;
};

#endif
