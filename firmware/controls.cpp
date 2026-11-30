//
// controls.cpp
//
// Rotary encoders and keys of the shieldXL
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "controls.h"
#include "config.h"
#include <circle/synchronize.h>
#include <assert.h>

static const unsigned EncoderPinA[CControls::Encoders] = {ENC1_PIN_A, ENC2_PIN_A, ENC3_PIN_A};
static const unsigned EncoderPinB[CControls::Encoders] = {ENC1_PIN_B, ENC2_PIN_B, ENC3_PIN_B};
static const unsigned KeyPin[CControls::Keys] = {KEY1_PIN, KEY2_PIN, KEY3_PIN};

// A key must read the same for this many polls before its state changes.
// Update() runs once per audio chunk (about 5 ms), so this is about 10 ms.
static const unsigned KeyDebounceCount = 2;

// Quadrature transition table, indexed by (old AB << 2) | new AB:
// +1 / -1 for a valid step, 0 for no change or an invalid double step.
static const s8 Transition[16] =
{
	 0, -1, +1,  0,
	+1,  0,  0, -1,
	-1,  0,  0, +1,
	 0, +1, -1,  0
};

static const u8 RestState = 3;		// A = B = 1, both contacts open

CControls::CControls (CGPIOManager *pGPIOManager)
:	m_pGPIOManager (pGPIOManager)
{
	for (unsigned i = 0; i < Encoders; i++)
	{
		m_Encoder[i].pPinA = nullptr;
		m_Encoder[i].pPinB = nullptr;
		m_Encoder[i].ucState = RestState;
		m_Encoder[i].nSteps = 0;
		m_Encoder[i].nDelta = 0;
	}

	for (unsigned i = 0; i < Keys; i++)
	{
		m_pKeyPin[i] = nullptr;
		m_bKeyDown[i] = FALSE;
		m_nKeyCount[i] = 0;
	}
}

CControls::~CControls (void)
{
	for (unsigned i = 0; i < Encoders; i++)
	{
		delete m_Encoder[i].pPinA;
		delete m_Encoder[i].pPinB;
	}

	for (unsigned i = 0; i < Keys; i++)
	{
		delete m_pKeyPin[i];
	}
}

boolean CControls::Initialize (void)
{
	assert (m_pGPIOManager != nullptr);

	for (unsigned i = 0; i < Encoders; i++)
	{
		TEncoder *pEncoder = &m_Encoder[i];

		pEncoder->pPinA = new CGPIOPin (EncoderPinA[i], GPIOModeInputPullUp, m_pGPIOManager);
		pEncoder->pPinB = new CGPIOPin (EncoderPinB[i], GPIOModeInputPullUp, m_pGPIOManager);

		pEncoder->ucState = (pEncoder->pPinA->Read () << 1) | pEncoder->pPinB->Read ();

		// Both pins share one handler; it reads both and decodes the change
		CGPIOPin *Pins[] = {pEncoder->pPinA, pEncoder->pPinB};
		for (CGPIOPin *pPin : Pins)
		{
			pPin->ConnectInterrupt (EncoderInterruptHandler, pEncoder);
			pPin->EnableInterrupt (GPIOInterruptOnRisingEdge);
			pPin->EnableInterrupt2 (GPIOInterruptOnFallingEdge);
		}
	}

	for (unsigned i = 0; i < Keys; i++)
	{
		m_pKeyPin[i] = new CGPIOPin (KeyPin[i], GPIOModeInputPullUp);
		m_bKeyDown[i] = m_pKeyPin[i]->Read () == LOW;
	}

	return TRUE;
}

int CControls::TakeDelta (unsigned nEncoder)
{
	assert (nEncoder < Encoders);

	EnterCritical (IRQ_LEVEL);
	int nDelta = m_Encoder[nEncoder].nDelta;
	m_Encoder[nEncoder].nDelta = 0;
	LeaveCritical ();

	return nDelta;
}

boolean CControls::Update (void)
{
	boolean bChanged = FALSE;

	for (unsigned i = 0; i < Keys; i++)
	{
		boolean bDown = m_pKeyPin[i]->Read () == LOW;
		if (bDown == m_bKeyDown[i])
		{
			m_nKeyCount[i] = 0;
			continue;
		}

		if (++m_nKeyCount[i] >= KeyDebounceCount)
		{
			m_bKeyDown[i] = bDown;
			m_nKeyCount[i] = 0;
			bChanged = TRUE;
		}
	}

	return bChanged;
}

boolean CControls::IsKeyDown (unsigned nKey) const
{
	assert (nKey < Keys);

	return m_bKeyDown[nKey];
}

void CControls::EncoderInterruptHandler (void *pParam)
{
	TEncoder *pEncoder = (TEncoder *) pParam;
	assert (pEncoder != nullptr);

	u8 ucNew = (pEncoder->pPinA->Read () << 1) | pEncoder->pPinB->Read ();
	u8 ucOld = pEncoder->ucState;
	if (ucNew == ucOld)
	{
		return;
	}

	pEncoder->nSteps += Transition[(ucOld << 2) | ucNew];
	pEncoder->ucState = ucNew;

	// Count one detent each time the encoder settles back at rest. Half a
	// cycle of travel is enough, which tolerates a missed edge.
	if (ucNew == RestState)
	{
		if (pEncoder->nSteps >= 2)
		{
			pEncoder->nDelta += ENC_DIRECTION;
		}
		else if (pEncoder->nSteps <= -2)
		{
			pEncoder->nDelta -= ENC_DIRECTION;
		}

		pEncoder->nSteps = 0;
	}
}
