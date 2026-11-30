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
#include <circle/util.h>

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

	// Noise diagnostics: cycle through audio paths that each leave out a
	// different part of the chain. The OLED shows the mode as 1..4 blocks.
	//   1 PASS    line-in -> Pi -> line-out (normal loopback)
	//   2 CODEC   codec-internal digital loopback, Pi not in the audio path
	//   3 SILENCE Pi sends digital zeros to the DAC
	//   4 MUTE    DAC muted in the codec, only the analog output stage left
	static const char *ModeNames[] = {"PASS", "CODEC", "SILENCE", "MUTE"};
	const unsigned nModes = 4;
	const unsigned nModeTicks = 10 * HZ;

	static u32 Buffer[AUDIO_CHUNK_SIZE];
	unsigned nMode = nModes - 1;		// first iteration switches to mode 0
	unsigned nModeStart = m_Timer.GetTicks () - nModeTicks;

	while (m_pSound->IsActive ())
	{
		if (m_Timer.GetTicks () - nModeStart >= nModeTicks)
		{
			nMode = (nMode + 1) % nModes;
			nModeStart = m_Timer.GetTicks ();

			m_Codec.SetDigitalLoopback (nMode == 1);
			m_Codec.SetMute (nMode == 3);

			LOGNOTE ("Mode %u: %s", nMode + 1, ModeNames[nMode]);
#ifdef USE_OLED
			ShowMode (nMode + 1);
#endif
		}

		int nBytes = m_pSound->Read (Buffer, sizeof Buffer);
		if (nBytes <= 0)
		{
			WaitForInterrupt ();	// sleep until the next DMA interrupt
			continue;
		}

		if (nMode != 0)
		{
			memset (Buffer, 0, nBytes);
		}

		m_pSound->Write (Buffer, nBytes);
	}

	return ShutdownHalt;
}

#ifdef USE_OLED
void CKernel::ShowMode (unsigned nBlocks)
{
	static u8 Frame[CSSD1322Display::FrameBytes];
	const unsigned W = CSSD1322Display::Width;

	memset (Frame, 0, sizeof Frame);
	for (unsigned i = 0; i < nBlocks; i++)
	{
		for (unsigned y = 20; y < 44; y++)
		{
			for (unsigned x = 8 + i * 30; x < 8 + i * 30 + 24; x++)
			{
				Frame[y * W + x] = CSSD1322Display::White;
			}
		}
	}

	m_Display.WriteFrame (Frame);
}
#endif
