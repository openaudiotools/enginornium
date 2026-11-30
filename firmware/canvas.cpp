//
// canvas.cpp
//
// 128x64 grayscale drawing surface for the OLED
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "canvas.h"
#include <circle/font.h>
#include <circle/util.h>

CCanvas::CCanvas (void)
:	m_Font (Font6x7)
{
	Clear ();
}

void CCanvas::Clear (u8 ucGray)
{
	memset (m_Frame, ucGray & 0x0F, sizeof m_Frame);
}

void CCanvas::SetPixel (unsigned x, unsigned y, u8 ucGray)
{
	if (x < Width && y < Height)
	{
		m_Frame[y * Width + x] = ucGray & 0x0F;
	}
}

void CCanvas::FillRect (unsigned x, unsigned y, unsigned w, unsigned h, u8 ucGray)
{
	for (unsigned j = y; j < y + h && j < Height; j++)
	{
		for (unsigned i = x; i < x + w && i < Width; i++)
		{
			m_Frame[j * Width + i] = ucGray & 0x0F;
		}
	}
}

void CCanvas::DrawRect (unsigned x, unsigned y, unsigned w, unsigned h, u8 ucGray)
{
	if (w == 0 || h == 0)
	{
		return;
	}

	FillRect (x, y, w, 1, ucGray);
	FillRect (x, y + h - 1, w, 1, ucGray);
	FillRect (x, y, 1, h, ucGray);
	FillRect (x + w - 1, y, 1, h, ucGray);
}

unsigned CCanvas::DrawText (unsigned x, unsigned y, const char *pText, u8 ucGray)
{
	const unsigned nCharWidth = m_Font.GetCharWidth ();
	const unsigned nCharHeight = m_Font.GetCharHeight ();

	for (; *pText != '\0'; pText++, x += nCharWidth)
	{
		for (unsigned j = 0; j < nCharHeight; j++)
		{
			CCharGenerator::TPixelLine Line = m_Font.GetPixelLine (*pText, j);

			for (unsigned i = 0; i < nCharWidth; i++)
			{
				if (m_Font.GetPixel (i, Line))
				{
					SetPixel (x + i, y + j, ucGray);
				}
			}
		}
	}

	return x;
}
