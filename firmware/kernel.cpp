//
// kernel.cpp
//
// Bring-up: audio loopback (CS4270 as I2S master, Circle's I2S device as
// slave in TX+RX mode, line-in to line-out through the Pi), controls test
// view, and step 4: TRS MIDI on uart0 with byte-for-byte thru and a monitor
// view (thru confirmed on hardware with a Pi 3B+). K1 switches between the
// MIDI and controls views. With SD_LOG_DRIVE defined (off by default),
// Circle's log and UART errors go to a new file per boot under SD:/logs;
// MIDI messages too if SD_LOG_MIDI is defined.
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

#ifndef CS4270_RESET_PIN
	#define CS4270_RESET_PIN	CCS4270::NoResetPin
#endif

LOGMODULE ("kernel");

CKernel::CKernel (void)
:	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_GPIOManager (&m_Interrupt),
	m_I2CMaster (CS4270_I2C_DEVICE, TRUE),
	m_Codec (&m_I2CMaster, CS4270_I2C_ADDRESS, CS4270_RESET_PIN),
	m_Controls (&m_GPIOManager),
	m_MIDISerial (&m_Interrupt, FALSE, MIDI_UART_DEVICE),
#ifdef USE_OLED
	m_SPIMaster (&m_Interrupt, OLED_SPI_CLOCK, 0, 0),
	m_Display (&m_SPIMaster, OLED_DC_PIN, OLED_RESET_PIN, OLED_CHIP_SELECT, OLED_SPI_CLOCK),
#endif
	m_pSound (nullptr),
	m_nEncoderValue {0, 0, 0},
	m_View (ViewMIDI),
	m_bKey1Down (FALSE),
	m_nMIDILogHead (0),
	m_nMIDILogCount (0),
	m_nMIDIBytes (0),
	m_nMIDIMessages (0),
	m_nMIDIClocks (0),
	m_nMIDIErrors (0),
	m_bMIDIDirty (FALSE)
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
	if (m_SDLog.Initialize (SD_LOG_DRIVE, SD_LOG_DIRECTORY))
	{
		m_SDLog.Service ();	// copies the boot messages so far
	}
#endif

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

	LOGNOTE ("TRS MIDI on uart0 at %u baud, thru on", MIDI_BAUD_RATE);

#ifdef USE_OLED
	Draw ();
	boolean bDirty = FALSE;
	unsigned nLastDraw = m_Timer.GetTicks ();
#endif

	static u32 Buffer[AUDIO_CHUNK_SIZE];

	// Keep the main loop quiet: no HDMI updates after start-up, and sleep
	// until the next interrupt when nothing is waiting. Constant CPU and
	// HDMI activity shows up as noise on the supply.
	while (m_pSound->IsActive ())
	{
		boolean bBusy = ServiceMIDI ();

		int nBytes = m_pSound->Read (Buffer, sizeof Buffer);
		if (nBytes > 0)
		{
			bBusy = TRUE;

			m_pSound->Write (Buffer, nBytes);

			// Controls: polled once per audio chunk (about 5 ms)
			for (unsigned i = 0; i < CControls::Encoders; i++)
			{
				int nDelta = m_Controls.TakeDelta (i);
				if (nDelta != 0)
				{
					m_nEncoderValue[i] += nDelta;
#ifdef USE_OLED
					bDirty |= m_View == ViewControls;
#endif
				}
			}

			if (m_Controls.Update ())
			{
				boolean bKey1Down = m_Controls.IsKeyDown (0);
				if (bKey1Down && !m_bKey1Down)
				{
					m_View = m_View == ViewMIDI ? ViewControls : ViewMIDI;
				}
				m_bKey1Down = bKey1Down;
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

		// At most one SD write every 2 s (or per 4 KB of log)
		m_SDLog.Service ();

		if (!bBusy)
		{
			// Check for MIDI again with IRQs masked, so a byte arriving
			// right now cannot be left waiting until the next audio
			// interrupt. WFI still wakes on the masked, pending IRQ.
			EnterCritical (IRQ_LEVEL);
			if (m_MIDISerial.AvailableForRead () == 0)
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
			m_SDLog.Write ("uart error %s", Errors[nError < 5 ? nError : 0]);

			m_nMIDIErrors++;
			m_MIDIParser.Reset ();

			continue;
		}

		// Thru: pass every byte on unchanged, before parsing
		m_MIDISerial.Write (Buffer, nResult);

		m_nMIDIBytes += nResult;

		for (int i = 0; i < nResult; i++)
		{
			TMIDIMessage Message;
			if (m_MIDIParser.Parse (Buffer[i], &Message))
			{
				LogMIDI (Message);
			}
		}
	}

	return bReceived;
}

void CKernel::LogMIDI (const TMIDIMessage &rMessage)
{
	m_nMIDIMessages++;

#ifdef SD_LOG_MIDI
	// Every message, clock and active sensing included
	CString Text;
	FormatMIDIMessage (rMessage, &Text);
	m_SDLog.Write ("in  %s", (const char *) Text);
#endif

	switch (rMessage.ucStatus)
	{
	case 0xF8:		// clock: 24 per quarter note, would flood the log
		m_nMIDIClocks++;
		return;

	case 0xFE:		// active sensing
		return;
	}

	m_MIDILog[m_nMIDILogHead] = rMessage;
	m_nMIDILogHead = (m_nMIDILogHead + 1) % MIDILogSize;
	if (m_nMIDILogCount < MIDILogSize)
	{
		m_nMIDILogCount++;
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
	// messages, newest at the bottom
	const unsigned nLine = m_Canvas.GetLineHeight () + 1;

	m_Canvas.Clear ();

	CString Text;
	Text.Format ("MIDI rx%6u err%u", m_nMIDIBytes, m_nMIDIErrors);
	m_Canvas.DrawText (0, 0, Text);

	Text.Format ("msg%6u clk%6u", m_nMIDIMessages, m_nMIDIClocks);
	m_Canvas.DrawText (0, nLine, Text, 8);

	m_Canvas.FillRect (0, 2 * nLine - 1, CCanvas::Width, 1, 3);

	for (unsigned i = 0; i < m_nMIDILogCount; i++)
	{
		unsigned nIndex = (m_nMIDILogHead + MIDILogSize - m_nMIDILogCount + i) % MIDILogSize;
		const TMIDIMessage &rMessage = m_MIDILog[nIndex];

		FormatMIDIMessage (rMessage, &Text);

		m_Canvas.DrawText (0, 2 * nLine + 1 + i * nLine, Text);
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
