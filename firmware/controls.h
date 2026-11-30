//
// controls.h
//
// Rotary encoders and keys of the shieldXL
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_controls_h
#define _enginornium_controls_h

#include <circle/gpiomanager.h>
#include <circle/gpiopin.h>
#include <circle/types.h>

/// \brief Three quadrature encoders (interrupt driven) and three keys (polled)
///
/// Hardware (okyeron/shieldXL): encoder commons and keys switch to GND through
/// 10k + 10n RC filters, with no external pull-ups, so the internal pull-ups
/// are enabled. At rest both encoder contacts are open (A = B = 1).
///
/// Encoder interrupts run on core 0. TakeDelta() and Update() are meant to be
/// called from the core 0 main loop.
class CControls
{
public:
	static const unsigned Encoders = 3;
	static const unsigned Keys = 3;

public:
	CControls (CGPIOManager *pGPIOManager);
	~CControls (void);

	boolean Initialize (void);

	/// \return Detents turned since the last call (positive = clockwise)
	int TakeDelta (unsigned nEncoder);

	/// \brief Poll and debounce the keys
	/// \return TRUE if any key changed state
	boolean Update (void);

	boolean IsKeyDown (unsigned nKey) const;

private:
	struct TEncoder
	{
		CGPIOPin *pPinA;
		CGPIOPin *pPinB;
		u8 ucState;		// last (A << 1) | B
		int nSteps;		// quadrature transitions since the last detent
		volatile int nDelta;	// detents not yet taken
	};

	static void EncoderInterruptHandler (void *pParam);
	void HandleEncoder (TEncoder *pEncoder);

private:
	CGPIOManager *m_pGPIOManager;

	TEncoder m_Encoder[Encoders];

	CGPIOPin *m_pKeyPin[Keys];
	boolean m_bKeyDown[Keys];
	unsigned m_nKeyCount[Keys];	// consecutive reads that disagree with m_bKeyDown
};

#endif
