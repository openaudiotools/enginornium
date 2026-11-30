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

#ifndef CS4270_RESET_PIN
	#define CS4270_RESET_PIN	CCS4270::NoResetPin
#endif

LOGMODULE ("kernel");

CKernel::CKernel (void)
:	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2CMaster (CS4270_I2C_DEVICE, TRUE),
	m_Codec (&m_I2CMaster, CS4270_I2C_ADDRESS, CS4270_RESET_PIN),
#ifdef USE_OLED
	m_SPIMaster (OLED_SPI_CLOCK, 0, 0, 0),
	m_Display (&m_SPIMaster, OLED_DC_PIN, OLED_RESET_PIN, OLED_CHIP_SELECT, OLED_SPI_CLOCK),
#endif
	m_pSound (nullptr)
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
	LOGNOTE ("Enginornium audio spike (" __DATE__ " " __TIME__ ")");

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
	// Test frame: gray ramp dark (left) to bright (right), white 1-pixel
	// border, solid 8x8 square in the top-left corner to check orientation
	static u8 Frame[CSSD1322Display::FrameBytes];
	const unsigned W = CSSD1322Display::Width;
	const unsigned H = CSSD1322Display::Height;
	for (unsigned y = 0; y < H; y++)
	{
		for (unsigned x = 0; x < W; x++)
		{
			u8 ucGray = (x / 8) & 0x0F;
			if (   x == 0 || x == W - 1 || y == 0 || y == H - 1
			    || (x < 10 && y < 10 && x >= 2 && y >= 2))
			{
				ucGray = CSSD1322Display::White;
			}

			Frame[y * W + x] = ucGray;
		}
	}

	m_Display.WriteFrame (Frame);
#endif

	static u32 Buffer[AUDIO_CHUNK_SIZE];

	// Keep the main loop quiet: no HDMI updates after start-up, and sleep
	// until the next DMA interrupt when no audio is waiting. Constant CPU
	// and HDMI activity shows up as noise on the supply.
	while (m_pSound->IsActive ())
	{
		int nBytes = m_pSound->Read (Buffer, sizeof Buffer);
		if (nBytes <= 0)
		{
			WaitForInterrupt ();
			continue;
		}

		m_pSound->Write (Buffer, nBytes);
	}

	return ShutdownHalt;
}
