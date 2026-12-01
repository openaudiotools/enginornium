//
// kernel.cpp
//
// Bring-up: audio loopback (CS4270 as I2S master, Circle's I2S device as
// slave in TX+RX mode, line-in to line-out through the Pi), controls test
// view, and step 4: TRS MIDI on uart0 with a monitor view (confirmed on
// hardware with a Pi 3B+). K1 switches between the
// MIDI and controls views. USB MIDI host (confirmed on a Pi 3B+): the first
// class-compliant USB MIDI device is used, and K2 sends a test burst to it.
// MIDI router (confirmed on a Pi 3B+): TRS and each USB cable are separate
// ports, routed whole message by message as set in config.h; K3 switches the
// USB routes on and off (off by default). The event log
// (off by default) goes to the SD card (SD_LOG_DRIVE) and/or over UDP to a
// PC (NET_LOG_SERVER); see config.h.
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
#include "kernel.h"
#include <circle/synchronize.h>
#include <circle/string.h>
#include <circle/util.h>

#ifndef CS4270_RESET_PIN
	#define CS4270_RESET_PIN	CCS4270::NoResetPin
#endif

LOGMODULE ("kernel");

CKernel::CKernel (void)
:	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),
#ifdef NET_LOG_SERVER
	m_Net (0, 0, 0, 0, "enginornium"),
#endif
	m_GPIOManager (&m_Interrupt),
	m_I2CMaster (CS4270_I2C_DEVICE, TRUE),
	m_Codec (&m_I2CMaster, CS4270_I2C_ADDRESS, CS4270_RESET_PIN),
	m_Controls (&m_GPIOManager),
	m_MIDISerial (&m_Interrupt, FALSE, MIDI_UART_DEVICE),
#ifdef NET_LOG_SERVER
	m_NetLog (&m_Net),
#endif
	m_USBMIDI (&m_USBHCI),
	m_MIDIOutputs (&m_MIDISerial, &m_USBMIDI),
	m_MIDIRouter (&m_MIDIOutputs),
#ifdef USE_OLED
	m_SPIMaster (&m_Interrupt, OLED_SPI_CLOCK, 0, 0),
	m_Display (&m_SPIMaster, OLED_DC_PIN, OLED_RESET_PIN, OLED_CHIP_SELECT, OLED_SPI_CLOCK),
#endif
	m_pSound (nullptr),
	m_nEncoderValue {0, 0, 0},
	m_View (ViewMIDI),
	m_bKeyDown {FALSE, FALSE, FALSE},
	m_nMIDILogHead (0),
	m_nMIDILogCount (0),
	m_nMIDIScroll (0),
	m_nMIDIBytes (0),
	m_nUSBBytes (0),
	m_nUSBIgnored (0),
	m_nMIDIMessages (0),
	m_nMIDIClocks (0),
	m_nMIDIErrors (0),
	m_nMIDIDropped (0),
	m_bMIDIDirty (FALSE),
	m_bUSBRoutes (FALSE),
	m_nLastSysExDropped (0),
	m_nLastTRSDropped (0),
	m_nLastUSBDropped (0)
{
	m_ActLED.Blink (5);	// show we are alive
}

CKernel::~CKernel (void)
{
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	if (bOK)
	{
		bOK = m_Screen.Initialize ();
	}

	if (bOK)
	{
		CDevice *pTarget = m_DeviceNameService.GetDevice (m_Options.GetLogDevice (), FALSE);
		if (pTarget == 0)
		{
			pTarget = &m_Screen;
		}

		bOK = m_Logger.Initialize (pTarget);
	}

	if (bOK)
	{
		bOK = m_Interrupt.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Timer.Initialize ();
	}

#ifdef SD_LOG_DRIVE
	if (bOK)
	{
		// No SD log is not fatal: the firmware runs without it
		if (!m_EMMC.Initialize ())
		{
			LOGWARN ("SD card init failed, no SD log");
		}
	}
#endif

	if (bOK)
	{
		// Plug and play: devices are found later by UpdatePlugAndPlay()
		bOK = m_USBHCI.Initialize ();
	}

#ifdef NET_LOG_SERVER
	if (bOK)
	{
		// Do not wait for the link or DHCP: the Ethernet chip of the 3B+
		// only appears with USB plug and play, and boot must not stall
		bOK = m_Net.Initialize (FALSE);
	}
#endif

	if (bOK)
	{
		bOK = m_MIDISerial.Initialize (MIDI_BAUD_RATE);
	}

	if (bOK)
	{
		// Raw bytes only: the default option turns 0x0A into 0x0D 0x0A
		m_MIDISerial.SetOptions (m_MIDISerial.GetOptions () & ~SERIAL_OPTION_ONLCR);
	}

	if (bOK)
	{
		bOK = m_I2CMaster.Initialize ();
	}

	if (bOK)
	{
		bOK = m_GPIOManager.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Controls.Initialize ();
	}

#ifdef USE_OLED
	if (bOK)
	{
		bOK = m_SPIMaster.Initialize ();
	}

	if (bOK)
	{
		m_Display.SetRotation (OLED_ROTATION);
		bOK = m_Display.Initialize ();
	}
#endif

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	LOGNOTE ("Enginornium bring-up (" __DATE__ " " __TIME__ ")");

#ifdef SD_LOG_DRIVE
	// Opened before audio starts: mounting and finding a free file name
	// take a while
	m_SDLog.Initialize (SD_LOG_DRIVE, SD_LOG_DIRECTORY);
#endif
	m_EventLog.AddSink (&m_SDLog);

#ifdef NET_LOG_SERVER
	static const u8 NetLogServer[] = NET_LOG_SERVER;
	m_NetLog.Initialize (NetLogServer, NET_LOG_PORT);
	m_EventLog.AddSink (&m_NetLog);
#endif

	m_EventLog.Service ();		// copies the boot messages so far

	// The codec must run its clocks before the Pi's I2S slave starts
	if (!m_Codec.Initialize (CCS4270::ModeMaster, CCS4270::FormatI2S))
	{
		LOGPANIC ("CS4270 init failed");
	}

	// No I2C master passed: Circle's codec probe does not know the CS4270
	m_pSound = new CI2SSoundBaseDevice (&m_Interrupt, AUDIO_SAMPLE_RATE, AUDIO_CHUNK_SIZE,
					    TRUE, nullptr, 0,
					    CI2SSoundBaseDevice::DeviceModeTXRX);

	if (   !m_pSound->AllocateQueue (AUDIO_QUEUE_MS)
	    || !m_pSound->AllocateReadQueue (AUDIO_QUEUE_MS))
	{
		LOGPANIC ("Cannot allocate sound queues");
	}

	m_pSound->SetWriteFormat (SoundFormatSigned24_32, 2);
	m_pSound->SetReadFormat (SoundFormatSigned24_32, 2);

	if (!m_pSound->Start ())
	{
		LOGPANIC ("Cannot start I2S");
	}

	LOGNOTE ("Looping line-in to line-out at %u Hz, chunk %u",
		 AUDIO_SAMPLE_RATE, AUDIO_CHUNK_SIZE);

	LOGNOTE ("TRS MIDI on uart0 at %u baud", MIDI_BAUD_RATE);

	ApplyRoutes ();

#ifdef USE_OLED
	Draw ();
	boolean bDirty = FALSE;
	unsigned nLastDraw = m_Timer.GetTicks ();
#endif

	static u32 Buffer[AUDIO_CHUNK_SIZE];

	// Keep the main loop quiet: no HDMI updates after start-up, and sleep
	// until the next interrupt when nothing is waiting. Constant CPU and
	// HDMI activity shows up as noise on the supply.
	unsigned nLastPlugAndPlay = m_Timer.GetTicks ();

	while (m_pSound->IsActive ())
	{
		boolean bBusy = ServiceMIDI ();
		bBusy |= ServiceUSBMIDI ();

		// USB messages routed in this pass go out in one transfer per cable
		m_MIDIOutputs.Flush ();
		CheckMIDIDrops ();

		// USB plug and play every 50 ms; enumerating a new device blocks
		// for a while, so audio may drop out once when one is plugged in
		if (m_Timer.GetTicks () - nLastPlugAndPlay >= MSEC2HZ (50))
		{
			nLastPlugAndPlay = m_Timer.GetTicks ();
			if (m_USBMIDI.Update ())
			{
				m_bMIDIDirty = TRUE;
			}
		}

		int nBytes = m_pSound->Read (Buffer, sizeof Buffer);
		if (nBytes > 0)
		{
			bBusy = TRUE;

			m_pSound->Write (Buffer, nBytes);

			// Controls: polled once per audio chunk (about 5 ms)
			for (unsigned i = 0; i < CControls::Encoders; i++)
			{
				int nDelta = m_Controls.TakeDelta (i);
				if (nDelta == 0)
				{
					continue;
				}

				if (i == 0 && m_View == ViewMIDI)
				{
					// E1 scrolls the MIDI history: counter-clockwise
					// goes back, clockwise towards the newest
					int nMax = m_nMIDILogCount > MIDIViewLines
						   ? (int) (m_nMIDILogCount - MIDIViewLines) : 0;
					int nScroll = (int) m_nMIDIScroll - nDelta;
					m_nMIDIScroll = nScroll < 0 ? 0 : nScroll > nMax ? nMax : nScroll;
#ifdef USE_OLED
					bDirty = TRUE;
#endif
					continue;
				}

				m_nEncoderValue[i] += nDelta;
#ifdef USE_OLED
				bDirty |= m_View == ViewControls;
#endif
			}

			if (m_Controls.Update ())
			{
				boolean bPressed[CControls::Keys];
				for (unsigned i = 0; i < CControls::Keys; i++)
				{
					boolean bDown = m_Controls.IsKeyDown (i);
					bPressed[i] = bDown && !m_bKeyDown[i];
					m_bKeyDown[i] = bDown;
				}

				if (bPressed[0])
				{
					m_View = m_View == ViewMIDI ? ViewControls : ViewMIDI;
				}

				if (bPressed[1])
				{
					SendUSBTestBurst ();
				}

				if (bPressed[2])
				{
					m_bUSBRoutes = !m_bUSBRoutes;
					ApplyRoutes ();
					m_bMIDIDirty = TRUE;
				}
#ifdef USE_OLED
				bDirty = TRUE;
#endif
			}
		}

#ifdef USE_OLED
		if (m_bMIDIDirty)
		{
			bDirty |= m_View == ViewMIDI;
			m_bMIDIDirty = FALSE;
		}

		// Redraw at most every 20 ms. A frame is 8 KB over SPI (~6.5 ms),
		// sent by DMA, so the loop keeps servicing MIDI meanwhile.
		if (   bDirty
		    && !m_Display.IsBusy ()
		    && m_Timer.GetTicks () - nLastDraw >= MSEC2HZ (20))
		{
			Draw ();
			bDirty = FALSE;
			nLastDraw = m_Timer.GetTicks ();
		}
#endif

		// SD: at most one write every 2 s (or per 4 KB); network: sent
		// as soon as DHCP is bound
		m_EventLog.Service ();

#ifdef NET_LOG_SERVER
		// Let the network tasks run (DHCP, ARP, receiving frames)
		m_Scheduler.Yield ();
#endif

		if (!bBusy)
		{
			// Check for MIDI again with IRQs masked, so a byte arriving
			// right now cannot be left waiting until the next audio
			// interrupt. WFI still wakes on the masked, pending IRQ.
			EnterCritical (IRQ_LEVEL);
			if (   m_MIDISerial.AvailableForRead () == 0
			    && !m_USBMIDI.HasData ())
			{
				WaitForInterrupt ();
			}
			LeaveCritical ();
		}
	}

	return ShutdownHalt;
}

static const char *MIDIMessageName (u8 ucStatus)
{
	if (ucStatus < 0xF0)
	{
		static const char *Names[] =
			{"NoteOff", "NoteOn", "PolyAT", "CC", "Prog", "ChanAT", "Bend"};

		return Names[(ucStatus >> 4) - 8];
	}

	switch (ucStatus)
	{
	case 0xF0:	return "SysEx";
	case 0xF1:	return "MTC";
	case 0xF2:	return "SongPos";
	case 0xF3:	return "SongSel";
	case 0xF6:	return "Tune";
	case 0xF7:	return "EOX";
	case 0xFA:	return "Start";
	case 0xFB:	return "Cont";
	case 0xF8:	return "Clock";
	case 0xFC:	return "Stop";
	case 0xFE:	return "Sense";
	case 0xFF:	return "Reset";
	default:	return "?";
	}
}

// One message in 21 characters or fewer, e.g. "90 3C 7F NoteOn    1"
static void FormatMIDIMessage (const TMIDIMessage &rMessage, CString *pText)
{
	if (rMessage.ucStatus == 0xF0)
	{
		pText->Format ("F0..%s SysEx %uB", rMessage.bSysExAborted ? "!!" : "F7",
			       rMessage.nLength);

		return;
	}

	CString Hex;
	Hex.Format ("%02X", rMessage.ucStatus);
	for (unsigned j = 1; j < rMessage.nLength; j++)
	{
		CString Byte;
		Byte.Format (" %02X", rMessage.ucData[j - 1]);
		Hex.Append (Byte);
	}

	pText->Format ("%-8s %-7s", (const char *) Hex, MIDIMessageName (rMessage.ucStatus));
	if (rMessage.ucStatus < 0xF0)
	{
		CString Channel;
		Channel.Format ("%3u", (rMessage.ucStatus & 0x0F) + 1);
		pText->Append (Channel);
	}
}

boolean CKernel::ServiceMIDI (void)
{
	boolean bReceived = FALSE;

	u8 Buffer[64];
	int nResult;
	while ((nResult = m_MIDISerial.Read (Buffer, sizeof Buffer)) != 0)
	{
		bReceived = TRUE;
		m_bMIDIDirty = TRUE;

		if (nResult < 0)
		{
			// -SERIAL_ERROR_*; the bytes around it may be damaged
			static const char *Errors[] = {"?", "break", "overrun", "framing", "parity"};
			unsigned nError = -nResult;
			m_EventLog.Write ("uart error %s", Errors[nError < 5 ? nError : 0]);

			m_nMIDIErrors++;
			m_MIDIRouter.ResetSource (CMIDIRouter::PortTRS);

			continue;
		}

		m_nMIDIBytes += nResult;

		// Each complete message is routed as soon as its last byte is in
		for (int i = 0; i < nResult; i++)
		{
			TMIDIMessage Message;
			if (m_MIDIRouter.Process (CMIDIRouter::PortTRS, Buffer[i], &Message))
			{
				LogMIDI (Message, 'T');
			}
		}
	}

	return bReceived;
}

boolean CKernel::ServiceUSBMIDI (void)
{
	boolean bReceived = FALSE;

	CUSBMIDIPort::TPacket Packet;
	while (m_USBMIDI.Read (&Packet))
	{
		bReceived = TRUE;
		m_bMIDIDirty = TRUE;

		if (!(USB_MIDI_CABLE_MASK & (1U << Packet.ucCable)))
		{
			m_nUSBIgnored++;
			continue;
		}

		m_nUSBBytes += Packet.nLength;

		// Each cable is its own source port with its own parser
		unsigned nSource = CMIDIRouter::USBPort (Packet.ucCable);
		for (unsigned i = 0; i < Packet.nLength; i++)
		{
			TMIDIMessage Message;
			if (m_MIDIRouter.Process (nSource, Packet.Data[i], &Message))
			{
				// USB messages are tagged with their cable number (0..F)
				LogMIDI (Message, "0123456789ABCDEF"[Packet.ucCable & 0x0F]);
			}
		}
	}

	return bReceived;
}

void CKernel::ApplyRoutes (void)
{
	struct TRoute
	{
		unsigned nSource;
		unsigned nDestination;
	};

	static const TRoute Routes[] = MIDI_ROUTES;
	static const TRoute USBRoutes[] = MIDI_ROUTES_USB;

	m_MIDIRouter.ClearRoutes ();

	for (const TRoute &rRoute : Routes)
	{
		m_MIDIRouter.AddRoute (rRoute.nSource, rRoute.nDestination);
	}

	if (m_bUSBRoutes)
	{
		for (const TRoute &rRoute : USBRoutes)
		{
			m_MIDIRouter.AddRoute (rRoute.nSource, rRoute.nDestination);
		}
	}

	m_EventLog.Write ("midi usb routes %s", m_bUSBRoutes ? "on" : "off");
}

void CKernel::CheckMIDIDrops (void)
{
	unsigned nSysEx = m_MIDIRouter.GetSysExDropped ();
	unsigned nTRS = m_MIDIOutputs.GetTRSDropped ();
	unsigned nUSB = m_MIDIOutputs.GetUSBDropped ();

	if (   nSysEx == m_nLastSysExDropped
	    && nTRS == m_nLastTRSDropped
	    && nUSB == m_nLastUSBDropped)
	{
		return;
	}

	m_EventLog.Write ("midi dropped: sysex %u, trs out %u, usb out %u",
			  nSysEx - m_nLastSysExDropped, nTRS - m_nLastTRSDropped,
			  nUSB - m_nLastUSBDropped);

	m_nMIDIDropped += (nSysEx - m_nLastSysExDropped) + (nTRS - m_nLastTRSDropped)
			  + (nUSB - m_nLastUSBDropped);
	m_bMIDIDirty = TRUE;

	m_nLastSysExDropped = nSysEx;
	m_nLastTRSDropped = nTRS;
	m_nLastUSBDropped = nUSB;
}

void CKernel::SendUSBTestBurst (void)
{
	// Complete messages, no running status, no clock (the H12MIDI Pro
	// drops F8 and FE): 26 messages, 76 bytes
	static const u8 Burst[] =
	{
		0x90, 0x3C, 0x7F,  0x80, 0x3C, 0x00,		// note on/off
		0xB0, 0x07, 0x64,  0xC0, 0x05,			// CC, program
		0xE0, 0x00, 0x40,  0xE0, 0x7F, 0x7F,		// pitch bend
		0xFA, 0xFC,					// start, stop
		0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7,		// SysEx
		0xB0, 0x0A, 0x0A,				// data byte 0A
		0x90, 0x40, 0x40,  0x91, 0x40, 0x40,  0x92, 0x40, 0x40,  0x93, 0x40, 0x40,
		0x94, 0x40, 0x40,  0x95, 0x40, 0x40,  0x96, 0x40, 0x40,  0x97, 0x40, 0x40,
		0x98, 0x40, 0x40,  0x99, 0x40, 0x40,  0x9A, 0x40, 0x40,  0x9B, 0x40, 0x40,
		0x9C, 0x40, 0x40,  0x9D, 0x40, 0x40,  0x9E, 0x40, 0x40,  0x9F, 0x40, 0x40
	};

	boolean bSent = m_USBMIDI.Send (0, Burst, sizeof Burst);

	// Show it in the history, since nothing else on screen changes
	TMIDIMessage Note;
	Note.ucStatus = bSent ? 0 : 1;
	Note.ucData[0] = 0;
	Note.ucData[1] = 0;
	Note.nLength = sizeof Burst;
	Note.bSysExAborted = FALSE;
	AddToHistory (Note, '>');
	m_bMIDIDirty = TRUE;

	m_EventLog.Write ("usb tx K2 test burst, %u bytes%s", (unsigned) sizeof Burst,
			  bSent ? "" : ": FAILED");
}

void CKernel::LogMIDI (const TMIDIMessage &rMessage, char chSource)
{
	m_nMIDIMessages++;

#ifdef LOG_MIDI
	// Every message, clock and active sensing included
	CString Text;
	FormatMIDIMessage (rMessage, &Text);
	if (chSource == 'T')
	{
		m_EventLog.Write ("trs %s", (const char *) Text);
	}
	else
	{
		m_EventLog.Write ("usb%c %s", chSource, (const char *) Text);
	}
#endif

	switch (rMessage.ucStatus)
	{
	case 0xF8:		// clock: 24 per quarter note, would flood the log
		m_nMIDIClocks++;
		return;

	case 0xFE:		// active sensing
		return;
	}

	AddToHistory (rMessage, chSource);
}

void CKernel::AddToHistory (const TMIDIMessage &rMessage, char chSource)
{
	m_MIDILog[m_nMIDILogHead].Message = rMessage;
	m_MIDILog[m_nMIDILogHead].chSource = chSource;
	m_nMIDILogHead = (m_nMIDILogHead + 1) % MIDILogSize;
	if (m_nMIDILogCount < MIDILogSize)
	{
		m_nMIDILogCount++;
	}

	// Scrolled back: keep the same messages in view while new ones arrive
	if (m_nMIDIScroll > 0)
	{
		unsigned nMax = m_nMIDILogCount > MIDIViewLines ? m_nMIDILogCount - MIDIViewLines : 0;
		if (m_nMIDIScroll < nMax)
		{
			m_nMIDIScroll++;
		}
	}
}

#ifdef USE_OLED
void CKernel::Draw (void)
{
	if (m_View == ViewMIDI)
	{
		DrawMIDI ();
	}
	else
	{
		DrawControls ();
	}
}

void CKernel::DrawMIDI (void)
{
	// Layout (21 x 8 characters): counters on two lines, then the last
	// messages, newest at the bottom, each with its source (T = TRS, or the
	// USB cable number 0..F). The font is 7 px high in an 8 px cell, so
	// 8 px per line fits 2 counter lines, a separator and 6 message lines.
	const unsigned nLine = m_Canvas.GetLineHeight ();
	const unsigned nLogY = 2 * nLine + 1;

	m_Canvas.Clear ();

	CString Text;
	// Bytes received on TRS and USB, then UART errors plus dropped messages
	Text.Format ("T:%5u U:%5u e:%u", m_nMIDIBytes, m_nUSBBytes,
		     m_nMIDIErrors + m_nMIDIDropped);
	m_Canvas.DrawText (0, 0, Text);

	Text.Format ("msg%5u clk%5u %s", m_nMIDIMessages, m_nMIDIClocks,
		     !m_USBMIDI.IsConnected () ? "---" : m_bUSBRoutes ? "rte" : "usb");
	m_Canvas.DrawText (0, nLine, Text, 8);

	m_Canvas.FillRect (0, 2 * nLine - 1, CCanvas::Width, 1, 3);

	// The window ends m_nMIDIScroll lines before the newest message
	unsigned nLines = m_nMIDILogCount < MIDIViewLines ? m_nMIDILogCount : MIDIViewLines;
	unsigned nNewest = (m_nMIDILogHead + MIDILogSize - 1 - m_nMIDIScroll) % MIDILogSize;

	for (unsigned i = 0; i < nLines; i++)
	{
		unsigned nIndex = (nNewest + MIDILogSize - (nLines - 1 - i)) % MIDILogSize;
		const TMIDILogEntry &rEntry = m_MIDILog[nIndex];

		if (rEntry.chSource == '>')
		{
			Text.Format ("> K2 burst %uB %s", rEntry.Message.nLength,
				     rEntry.Message.ucStatus ? "FAILED" : "sent");
		}
		else
		{
			CString Message;
			FormatMIDIMessage (rEntry.Message, &Message);
			Text.Format ("%c %s", rEntry.chSource, (const char *) Message);
		}

		m_Canvas.DrawText (0, nLogY + i * nLine, Text);
	}

	// Scrollbar in the 2 px right of the text (21 x 6 = 126 px), only
	// while scrolled back
	if (m_nMIDIScroll > 0)
	{
		const unsigned nTrackH = MIDIViewLines * nLine - 1;
		unsigned nThumbH = nTrackH * MIDIViewLines / m_nMIDILogCount;
		if (nThumbH < 3)
		{
			nThumbH = 3;
		}
		unsigned nRange = m_nMIDILogCount - MIDIViewLines;
		unsigned nThumbY = (nTrackH - nThumbH) * (nRange - m_nMIDIScroll) / nRange;

		m_Canvas.FillRect (127, nLogY, 1, nTrackH, 3);
		m_Canvas.FillRect (126, nLogY + nThumbY, 2, nThumbH, CCanvas::White);
	}

	m_Display.StartWriteFrame (m_Canvas.GetFrame ());
}

void CKernel::DrawControls (void)
{
	// Layout (6x8 font): title, one line per encoder with its value and a
	// position marker, and one box per key that fills while it is held
	const unsigned nLine = m_Canvas.GetLineHeight () + 1;

	m_Canvas.Clear ();
	m_Canvas.DrawText (0, 0, "ENGINORNIUM controls", 8);

	for (unsigned i = 0; i < CControls::Encoders; i++)
	{
		unsigned y = 12 + i * nLine;

		CString Text;
		Text.Format ("E%u %5d", i + 1, m_nEncoderValue[i]);
		m_Canvas.DrawText (0, y, Text);

		// Track 64 px wide; the marker wraps every 64 detents
		const unsigned nTrackX = 60, nTrackW = 64;
		m_Canvas.FillRect (nTrackX, y + 3, nTrackW, 1, 3);
		int nPos = m_nEncoderValue[i] % (int) nTrackW;
		if (nPos < 0)
		{
			nPos += nTrackW;
		}
		m_Canvas.FillRect (nTrackX + nPos, y, 2, 7, CCanvas::White);
	}

	for (unsigned i = 0; i < CControls::Keys; i++)
	{
		unsigned x = 4 + i * 42;
		unsigned y = 44;

		boolean bDown = m_Controls.IsKeyDown (i);
		if (bDown)
		{
			m_Canvas.FillRect (x, y, 36, 18, CCanvas::White);
		}
		else
		{
			m_Canvas.DrawRect (x, y, 36, 18, 6);
		}

		CString Label;
		Label.Format ("K%u", i + 1);
		m_Canvas.DrawText (x + 12, y + 6, Label, bDown ? CCanvas::Black : CCanvas::White);
	}

	m_Display.StartWriteFrame (m_Canvas.GetFrame ());
}
#endif
