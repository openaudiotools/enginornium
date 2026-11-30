//
// canvas.h
//
// 128x64 grayscale drawing surface for the OLED
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_canvas_h
#define _enginornium_canvas_h

#include <circle/chargenerator.h>
#include <circle/types.h>

/// \brief Frame in the format CSSD1322Display::WriteFrame() takes:
///	   128x64, row-major, one gray level (0..15) per byte
class CCanvas
{
public:
	static const unsigned Width = 128;
	static const unsigned Height = 64;

	static const u8 Black = 0;
	static const u8 White = 15;

public:
	CCanvas (void);

	void Clear (u8 ucGray = Black);

	void SetPixel (unsigned x, unsigned y, u8 ucGray);
	void FillRect (unsigned x, unsigned y, unsigned w, unsigned h, u8 ucGray);
	void DrawRect (unsigned x, unsigned y, unsigned w, unsigned h, u8 ucGray);

	/// \brief Draw text in the 6x7 font (cells are 6x8: 21 columns, 8 lines)
	/// \return X position after the last character
	unsigned DrawText (unsigned x, unsigned y, const char *pText, u8 ucGray = White);

	unsigned GetCharWidth (void) const	{ return m_Font.GetCharWidth (); }
	unsigned GetLineHeight (void) const	{ return m_Font.GetCharHeight (); }

	const u8 *GetFrame (void) const		{ return m_Frame; }

private:
	CCharGenerator m_Font;

	u8 m_Frame[Width * Height];
};

#endif
