/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "ui_rect.h"

#include "ui.h"

#include <game/client/components/freedomclient/menu_theme.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <base/dbg.h>
#include <base/math.h>

#include <algorithm>
#include <cmath>

IGraphics *CUIRect::ms_pGraphics = nullptr;

void CUIRect::HSplitMid(CUIRect *pTop, CUIRect *pBottom, float Spacing) const
{
	CUIRect r = *this;
	const float Cut = r.h / 2;
	const float HalfSpacing = Spacing / 2;

	if(pTop)
	{
		pTop->x = r.x;
		pTop->y = r.y;
		pTop->w = r.w;
		pTop->h = Cut - HalfSpacing;
	}

	if(pBottom)
	{
		pBottom->x = r.x;
		pBottom->y = r.y + Cut + HalfSpacing;
		pBottom->w = r.w;
		pBottom->h = Cut - HalfSpacing;
	}
}

void CUIRect::HSplitTop(float Cut, CUIRect *pTop, CUIRect *pBottom) const
{
	CUIRect r = *this;

	if(pTop)
	{
		pTop->x = r.x;
		pTop->y = r.y;
		pTop->w = r.w;
		pTop->h = Cut;
	}

	if(pBottom)
	{
		pBottom->x = r.x;
		pBottom->y = r.y + Cut;
		pBottom->w = r.w;
		pBottom->h = r.h - Cut;
	}
}

void CUIRect::HSplitBottom(float Cut, CUIRect *pTop, CUIRect *pBottom) const
{
	CUIRect r = *this;

	if(pTop)
	{
		pTop->x = r.x;
		pTop->y = r.y;
		pTop->w = r.w;
		pTop->h = r.h - Cut;
	}

	if(pBottom)
	{
		pBottom->x = r.x;
		pBottom->y = r.y + r.h - Cut;
		pBottom->w = r.w;
		pBottom->h = Cut;
	}
}

void CUIRect::VSplitMid(CUIRect *pLeft, CUIRect *pRight, float Spacing) const
{
	CUIRect r = *this;
	const float Cut = r.w / 2;
	const float HalfSpacing = Spacing / 2;

	if(pLeft)
	{
		pLeft->x = r.x;
		pLeft->y = r.y;
		pLeft->w = Cut - HalfSpacing;
		pLeft->h = r.h;
	}

	if(pRight)
	{
		pRight->x = r.x + Cut + HalfSpacing;
		pRight->y = r.y;
		pRight->w = Cut - HalfSpacing;
		pRight->h = r.h;
	}
}

void CUIRect::VSplitLeft(float Cut, CUIRect *pLeft, CUIRect *pRight) const
{
	CUIRect r = *this;

	if(pLeft)
	{
		pLeft->x = r.x;
		pLeft->y = r.y;
		pLeft->w = Cut;
		pLeft->h = r.h;
	}

	if(pRight)
	{
		pRight->x = r.x + Cut;
		pRight->y = r.y;
		pRight->w = r.w - Cut;
		pRight->h = r.h;
	}
}

void CUIRect::VSplitRight(float Cut, CUIRect *pLeft, CUIRect *pRight) const
{
	CUIRect r = *this;

	if(pLeft)
	{
		pLeft->x = r.x;
		pLeft->y = r.y;
		pLeft->w = r.w - Cut;
		pLeft->h = r.h;
	}

	if(pRight)
	{
		pRight->x = r.x + r.w - Cut;
		pRight->y = r.y;
		pRight->w = Cut;
		pRight->h = r.h;
	}
}

void CUIRect::Margin(vec2 Cut, CUIRect *pOtherRect) const
{
	CUIRect r = *this;

	pOtherRect->x = r.x + Cut.x;
	pOtherRect->y = r.y + Cut.y;
	pOtherRect->w = r.w - 2 * Cut.x;
	pOtherRect->h = r.h - 2 * Cut.y;
}

void CUIRect::Margin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(Cut, Cut), pOtherRect);
}

void CUIRect::VMargin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(Cut, 0.0f), pOtherRect);
}

void CUIRect::HMargin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(0.0f, Cut), pOtherRect);
}

bool CUIRect::Inside(vec2 Point) const
{
	return Point.x >= x && Point.x < x + w && Point.y >= y && Point.y < y + h;
}

static bool gs_HasVisiblePart = false;
static CUIRect gs_VisiblePart;
static CUIRect gs_VisibleScreen;

void CUIRect::SetVisiblePart(const CUIRect *pPart, const CUIRect *pScreen)
{
	gs_HasVisiblePart = pPart != nullptr;
	if(pPart)
	{
		gs_VisiblePart = *pPart;
		gs_VisibleScreen = *pScreen;
	}
}

bool CUIRect::IsOutOfSight(float Margin) const
{
	if(!gs_HasVisiblePart || (y + h + Margin >= gs_VisiblePart.y && y - Margin <= gs_VisiblePart.y + gs_VisiblePart.h))
		return false;
	// other coordinates are used for example in the previews
	const CScreenRect Screen = ms_pGraphics->GetScreen();
	return Screen.m_TopLeft.x == 0.0f && Screen.m_TopLeft.y == 0.0f && Screen.m_BottomRight.x == gs_VisibleScreen.w && Screen.m_BottomRight.y == gs_VisibleScreen.h;
}

void CUIRect::Draw(ColorRGBA Color, int Corners, float Rounding) const
{
	if(gs_HasVisiblePart && IsOutOfSight(4.0f))
		return;
	if(MenuTheme::IsActive())
		MenuTheme::Draw(*this, Color, Corners, Rounding);
	else
		DrawPlain(Color, Corners, Rounding);
}

void CUIRect::DrawPlain(ColorRGBA Color, int Corners, float Rounding) const
{
	// Freedom look: soften the edges of rounded boxes (one-pixel feather), the
	// plain rounded rect has hard aliased edges that look jagged on pills.
	// The two layers are blended so the inside keeps exactly the requested alpha.
	if((CUi::ms_FreedomStyle || g_Config.m_FcMenuRedesign) && Rounding > 0.0f && Corners != 0 && Color.a > 0.0f && w > 4.0f && h > 4.0f)
	{
		// the shape and its feather share one batch: the same quads in the same order as
		// DrawRect + a separate feather batch, but one draw call instead of two
		ms_pGraphics->TextureClear();
		ms_pGraphics->QuadsBegin();
		ms_pGraphics->SetColor(Color);
		ms_pGraphics->DrawRectExt(x, y, w, h, Rounding, Corners);
		DrawEdgeFeather(Color, Corners, std::min(Rounding, std::min(w, h) / 2.0f));
		ms_pGraphics->QuadsEnd();
	}
	else
		ms_pGraphics->DrawRect(x, y, w, h, Color, Corners, Rounding);
}

namespace
{
// sines and cosines of the feather arcs (16 segments per quarter circle), computed once
constexpr int FEATHER_SEGMENTS = 16;
struct SFeatherArcTable
{
	float m_aCos[FEATHER_SEGMENTS + 1];
	float m_aSin[FEATHER_SEGMENTS + 1];
	SFeatherArcTable()
	{
		const float Step = pi / 2.0f / FEATHER_SEGMENTS;
		for(int i = 0; i <= FEATHER_SEGMENTS; ++i)
		{
			m_aCos[i] = std::cos(i * Step);
			m_aSin[i] = std::sin(i * Step);
		}
	}
};
const SFeatherArcTable gs_FeatherArcTable;
} // namespace

// Freedom: one-pixel anti-aliasing ring just OUTSIDE the shape. The shape itself is
// drawn exactly at its size, so the rounding never changes, and nothing overlaps it.
// Must be called inside an open untextured quad batch (see Draw).
void CUIRect::DrawEdgeFeather(ColorRGBA Color, int Corners, float Rounding) const
{
	const CScreenRect Screen = ms_pGraphics->GetScreen();
	// ~1.5 screen pixels wide, fading from the shape color to fully transparent:
	// a real soft edge instead of the hard, stair-stepped rasterized curve
	const float F = 1.5f * (Screen.m_BottomRight.x - Screen.m_TopLeft.x) / std::max(ms_pGraphics->ScreenWidth(), 1);
	const float rTL = (Corners & IGraphics::CORNER_TL) ? Rounding : 0.0f;
	const float rTR = (Corners & IGraphics::CORNER_TR) ? Rounding : 0.0f;
	const float rBL = (Corners & IGraphics::CORNER_BL) ? Rounding : 0.0f;
	const float rBR = (Corners & IGraphics::CORNER_BR) ? Rounding : 0.0f;
	const ColorRGBA In = Color.WithMultipliedAlpha(0.85f);
	const ColorRGBA Out = Color.WithAlpha(0.0f);

	// straight edges (vertex order: top-left, top-right, bottom-left, bottom-right).
	// A side is only softened when one of its corners is rounded: a side with two sharp
	// corners is a joint (stacked scoreboard team rows, segmented buttons, tabs on a
	// panel) and a soft edge there shows up as a thin line between the joined shapes.
	if(rTL > 0.0f || rTR > 0.0f)
	{
		ms_pGraphics->SetColor4(Out, Out, In, In);
		const IGraphics::CQuadItem Top(x + rTL, y - F, w - rTL - rTR, F);
		ms_pGraphics->QuadsDrawTL(&Top, 1);
	}
	if(rBL > 0.0f || rBR > 0.0f)
	{
		ms_pGraphics->SetColor4(In, In, Out, Out);
		const IGraphics::CQuadItem Bottom(x + rBL, y + h, w - rBL - rBR, F);
		ms_pGraphics->QuadsDrawTL(&Bottom, 1);
	}
	if(rTL > 0.0f || rBL > 0.0f)
	{
		ms_pGraphics->SetColor4(Out, In, Out, In);
		const IGraphics::CQuadItem Left(x - F, y + rTL, F, h - rTL - rBL);
		ms_pGraphics->QuadsDrawTL(&Left, 1);
	}
	if(rTR > 0.0f || rBR > 0.0f)
	{
		ms_pGraphics->SetColor4(In, Out, In, Out);
		const IGraphics::CQuadItem Right(x + w, y + rTR, F, h - rTR - rBR);
		ms_pGraphics->QuadsDrawTL(&Right, 1);
	}
	// arc vertices are (inner1, outer1, inner2, outer2); freeform point k takes color slot k,
	// and SetColor4 fills the slots as (TL, TR, BR, BL), so point 2 = BottomRight, point 3 = BottomLeft
	ms_pGraphics->SetColor4(In, Out, Out, In);

	// corners: arc ring for rounded corners, a small square for sharp ones
	constexpr int Segments = FEATHER_SEGMENTS;
	const int Step = IGraphics::RoundedCornerStep(Rounding * ms_pGraphics->ScreenWidth() / std::max(Screen.m_BottomRight.x - Screen.m_TopLeft.x, 0.001f));
	const SFeatherArcTable &Table = gs_FeatherArcTable;
	struct SCorner
	{
		float m_R, m_Cx, m_Cy, m_Sx, m_Sy; // radius, arc center, direction signs
	};
	const SCorner aCorners[4] = {
		{rTL, x + rTL, y + rTL, -1.0f, -1.0f},
		{rTR, x + w - rTR, y + rTR, 1.0f, -1.0f},
		{rBL, x + rBL, y + h - rBL, -1.0f, 1.0f},
		{rBR, x + w - rBR, y + h - rBR, 1.0f, 1.0f},
	};
	for(const SCorner &C : aCorners)
	{
		if(C.m_R <= 0.0f)
			continue; // sharp corner: the edge strips are enough
		IGraphics::CFreeformItem aArc[Segments];
		int NumPieces = 0;
		for(int i = 0; i < Segments; i += Step)
		{
			const float Ca1 = Table.m_aCos[i] * C.m_Sx, Sa1 = Table.m_aSin[i] * C.m_Sy;
			const float Ca2 = Table.m_aCos[i + Step] * C.m_Sx, Sa2 = Table.m_aSin[i + Step] * C.m_Sy;
			const float Ri = C.m_R, Ro = C.m_R + F;
			aArc[NumPieces++] = IGraphics::CFreeformItem(
				C.m_Cx + Ca1 * Ri, C.m_Cy + Sa1 * Ri,
				C.m_Cx + Ca1 * Ro, C.m_Cy + Sa1 * Ro,
				C.m_Cx + Ca2 * Ri, C.m_Cy + Sa2 * Ri,
				C.m_Cx + Ca2 * Ro, C.m_Cy + Sa2 * Ro);
		}
		ms_pGraphics->QuadsDrawFreeform(aArc, NumPieces);
	}
}

void CUIRect::DrawFrame(ColorRGBA Color, float Rounding) const
{
	const CScreenRect Screen = ms_pGraphics->GetScreen();
	const float Pixel = (Screen.m_BottomRight.x - Screen.m_TopLeft.x) / std::max(ms_pGraphics->ScreenWidth(), 1);
	const float R = std::clamp(Rounding, Pixel * 3.0f, std::max(std::min(w, h) / 2.0f, Pixel * 3.0f));
	const int Step = IGraphics::RoundedCornerStep(R / std::max(Pixel, 0.0001f));
	const SFeatherArcTable &Table = gs_FeatherArcTable;
	const ColorRGBA Clear = Color.WithAlpha(0.0f);
	// from the outside to the inside: gets visible, full, disappears
	const float Full = std::max(Pixel, 0.6f);
	const float aInset[4] = {-Pixel * 0.5f, Pixel * 0.5f, Full, Full + Pixel};
	const ColorRGBA aColors[4] = {Clear, Color, Color, Clear};

	ms_pGraphics->TextureClear();
	ms_pGraphics->QuadsBegin();
	for(int Band = 0; Band < 3; ++Band)
	{
		const float o = aInset[Band], i = aInset[Band + 1];
		if(i <= o)
			continue;
		const ColorRGBA &Out = aColors[Band], &In = aColors[Band + 1];
		// freeform point 2 and 3 take the last two colors in reverse, see DrawEdgeFeather
		ms_pGraphics->SetColor4(Out, Out, In, In);
		const IGraphics::CFreeformItem aSides[4] = {
			{x + R, y + o, x + w - R, y + o, x + R, y + i, x + w - R, y + i},
			{x + R, y + h - o, x + w - R, y + h - o, x + R, y + h - i, x + w - R, y + h - i},
			{x + o, y + R, x + o, y + h - R, x + i, y + R, x + i, y + h - R},
			{x + w - o, y + R, x + w - o, y + h - R, x + w - i, y + R, x + w - i, y + h - R}};
		ms_pGraphics->QuadsDrawFreeform(aSides, 4);
		const float Ro = R - o, Ri = std::max(R - i, 0.0f);
		for(int Corner = 0; Corner < 4; ++Corner)
		{
			const float Sx = Corner & 1 ? 1.0f : -1.0f, Sy = Corner & 2 ? 1.0f : -1.0f;
			const float Cx = Corner & 1 ? x + w - R : x + R, Cy = Corner & 2 ? y + h - R : y + R;
			IGraphics::CFreeformItem aArc[FEATHER_SEGMENTS];
			int NumPieces = 0;
			for(int s = 0; s < FEATHER_SEGMENTS; s += Step)
			{
				const float Ca1 = Table.m_aCos[s] * Sx, Sa1 = Table.m_aSin[s] * Sy, Ca2 = Table.m_aCos[s + Step] * Sx, Sa2 = Table.m_aSin[s + Step] * Sy;
				aArc[NumPieces++] = IGraphics::CFreeformItem(Cx + Ca1 * Ro, Cy + Sa1 * Ro, Cx + Ca2 * Ro, Cy + Sa2 * Ro, Cx + Ca1 * Ri, Cy + Sa1 * Ri, Cx + Ca2 * Ri, Cy + Sa2 * Ri);
			}
			ms_pGraphics->QuadsDrawFreeform(aArc, NumPieces);
		}
	}
	ms_pGraphics->QuadsEnd();
}

void CUIRect::Draw4(ColorRGBA ColorTopLeft, ColorRGBA ColorTopRight, ColorRGBA ColorBottomLeft, ColorRGBA ColorBottomRight, int Corners, float Rounding) const
{
	ms_pGraphics->DrawRect4(x, y, w, h, ColorTopLeft, ColorTopRight, ColorBottomLeft, ColorBottomRight, Corners, Rounding);
}

void CUIRect::DrawOutline(ColorRGBA Color) const
{
	const IGraphics::CLineItem aArray[] = {
		IGraphics::CLineItem(x, y, x + w, y),
		IGraphics::CLineItem(x + w, y, x + w, y + h),
		IGraphics::CLineItem(x + w, y + h, x, y + h),
		IGraphics::CLineItem(x, y + h, x, y)};
	ms_pGraphics->TextureClear();
	ms_pGraphics->LinesBegin();
	ms_pGraphics->SetColor(Color);
	ms_pGraphics->LinesDraw(aArray, std::size(aArray));
	ms_pGraphics->LinesEnd();
}
