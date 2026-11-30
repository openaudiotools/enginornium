//
// kernel.cpp
//
// Bring-up step 2: audio spike. Initialise the CS4270 as I2S master,
// run Circle's I2S device as slave in TX+RX mode and loop line-in to
// line-out through the Pi.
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
	m_GPIOManager (&m_Interrupt),
	m_I2CMaster (CS4270_I2C_DEVICE, TRUE),
	m_Codec (&m_I2CMaster, CS4270_I2C_ADDRESS, CS4270_RESET_PIN),
	m_Controls (&m_GPIOManager),
#ifdef USE_OLED
	m_SPIMaster (OLED_SPI_CLOCK, 0, 0, 0),
	m_Display (&m_SPIMaster, OLED_DC_PIN, OLED_RESET_PIN, OLED_CHIP_SELECT, OLED_SPI_CLOCK),
#endif
	m_pSound (nullptr),
	m_nEncoderValue {0, 0, 0}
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

#ifdef USE_OLED
	DrawControls ();
	boolean bDirty = FALSE;
	unsigned nLastDraw = m_Timer.GetTicks ();
#endif

	static u32 Buffer[AUDIO_CHUNK_SIZE];

	// Keep the main loop quiet: no HDMI updates after start-up, and sleep
	// until the next interrupt when no audio is waiting. Constant CPU and
	// HDMI activity shows up as noise on the supply.
	while (m_pSound->IsActive ())
	{
		int nBytes = m_pSound->Read (Buffer, sizeof Buffer);
		if (nBytes <= 0)
		{
			WaitForInterrupt ();
			continue;
		}

		m_pSound->Write (Buffer, nBytes);

		// Controls: polled once per audio chunk (about 5 ms)
		for (unsigned i = 0; i < CControls::Encoders; i++)
		{
			int nDelta = m_Controls.TakeDelta (i);
			if (nDelta != 0)
			{
				m_nEncoderValue[i] += nDelta;
#ifdef USE_OLED
				bDirty = TRUE;
#endif
			}
		}

		if (m_Controls.Update ())
		{
#ifdef USE_OLED
			bDirty = TRUE;
#endif
		}

#ifdef USE_OLED
		// Redraw at most every 20 ms; a frame is 8 KB over SPI (~6.5 ms)
		if (bDirty && m_Timer.GetTicks () - nLastDraw >= MSEC2HZ (20))
		{
			DrawControls ();
			bDirty = FALSE;
			nLastDraw = m_Timer.GetTicks ();
		}
#endif
	}

	return ShutdownHalt;
}

#ifdef USE_OLED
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

	m_Display.WriteFrame (m_Canvas.GetFrame ());
}
#endif
