#include "menu_theme.h"

#include <base/math.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/ui_rect.h>

#include <algorithm>

namespace
{
struct STheme
{
	bool m_Active = false;
	bool m_OverGame = false;
	int m_Style = MenuTheme::STYLE_GLASS;
	ColorRGBA m_Accent = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
	ColorRGBA m_Panel = ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f);
	ColorRGBA m_Background = ColorRGBA(0.085f, 0.085f, 0.1f, 1.0f);
	ColorRGBA m_Text = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
	unsigned m_Hash = 0;
};
STheme gs_Theme;

ColorRGBA FromConfig(unsigned Color)
{
	return color_cast<ColorRGBA>(ColorHSLA(Color)).WithAlpha(1.0f);
}

float Brightness(const ColorRGBA &Color)
{
	return Color.r * 0.299f + Color.g * 0.587f + Color.b * 0.114f;
}

// 1 for shades of gray, 0 for real colors like the red of a warning
float Grayness(const ColorRGBA &Color)
{
	const float Difference = std::max({Color.r, Color.g, Color.b}) - std::min({Color.r, Color.g, Color.b});
	return std::clamp(1.0f - (Difference - 0.05f) / 0.05f, 0.0f, 1.0f);
}

void ReadConfig()
{
	const unsigned Hash = ((((g_Config.m_FcMenuStyle * 31u + g_Config.m_FcMenuColorAccent) * 31u + g_Config.m_FcMenuColorPanel) * 31u + g_Config.m_FcMenuColorBackground) * 31u + g_Config.m_FcMenuColorText) * 31u + 1u;
	if(Hash == gs_Theme.m_Hash)
		return;
	gs_Theme.m_Hash = Hash;
	gs_Theme.m_Style = std::clamp(g_Config.m_FcMenuStyle, 0, (int)MenuTheme::NUM_STYLES - 1);
	gs_Theme.m_Accent = FromConfig(g_Config.m_FcMenuColorAccent);
	gs_Theme.m_Panel = FromConfig(g_Config.m_FcMenuColorPanel);
	gs_Theme.m_Text = FromConfig(g_Config.m_FcMenuColorText);
	gs_Theme.m_Background = g_Config.m_FcMenuColorBackground == DefaultConfig::FcMenuColorBackground ? STheme().m_Background : FromConfig(g_Config.m_FcMenuColorBackground);
}
}

namespace MenuTheme
{
CScope::CScope(ITextRender *pTextRender, bool OverGame) :
	m_pTextRender(pTextRender), m_WasActive(gs_Theme.m_Active), m_WasOverGame(gs_Theme.m_OverGame)
{
	gs_Theme.m_OverGame = OverGame;
	ReadConfig();
	gs_Theme.m_Active = g_Config.m_FcMenuRedesign && (gs_Theme.m_Style != STYLE_GLASS || !HasUsualColors());
	m_pTextRender->SetTint(gs_Theme.m_Active ? gs_Theme.m_Text : ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
}

CScope::~CScope()
{
	gs_Theme.m_OverGame = m_WasOverGame;
	gs_Theme.m_Active = m_WasActive;
	if(!m_WasActive)
		m_pTextRender->SetTint(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
}

CPause::CPause() :
	m_WasActive(gs_Theme.m_Active)
{
	gs_Theme.m_Active = false;
}

CPause::~CPause()
{
	gs_Theme.m_Active = m_WasActive;
}

bool IsActive()
{
	return gs_Theme.m_Active;
}

int Style()
{
	return gs_Theme.m_Active ? gs_Theme.m_Style : (int)STYLE_GLASS;
}

bool HasUsualColors()
{
	return g_Config.m_FcMenuColorAccent == DefaultConfig::FcMenuColorAccent && g_Config.m_FcMenuColorPanel == DefaultConfig::FcMenuColorPanel &&
	       g_Config.m_FcMenuColorBackground == DefaultConfig::FcMenuColorBackground && g_Config.m_FcMenuColorText == DefaultConfig::FcMenuColorText;
}

void SetUsualColors()
{
	g_Config.m_FcMenuColorAccent = DefaultConfig::FcMenuColorAccent;
	g_Config.m_FcMenuColorPanel = DefaultConfig::FcMenuColorPanel;
	g_Config.m_FcMenuColorBackground = DefaultConfig::FcMenuColorBackground;
	g_Config.m_FcMenuColorText = DefaultConfig::FcMenuColorText;
}

unsigned Hash()
{
	return gs_Theme.m_Active ? gs_Theme.m_Hash : 0;
}

ColorRGBA Map(ColorRGBA Color)
{
	if(!gs_Theme.m_Active)
		return Color;
	const float Gray = Grayness(Color);
	if(Gray <= 0.0f)
		return Color;
	const ColorRGBA &From = gs_Theme.m_Panel, &To = gs_Theme.m_Accent;
	return ColorRGBA(
		mix(Color.r, From.r + (To.r - From.r) * Color.r, Gray),
		mix(Color.g, From.g + (To.g - From.g) * Color.g, Gray),
		mix(Color.b, From.b + (To.b - From.b) * Color.b, Gray), Color.a);
}

static ColorRGBA StyleBackground(int Style, bool Bottom)
{
	static const float s_aaFactors[NUM_STYLES][2] = {{0.18f, 1.0f}, {0.8f, 0.8f}, {0.3f, 0.3f}, {1.2f, 0.3f}};
	const ColorRGBA &Back = gs_Theme.m_Background;
	// a bright background must not get dark, nothing could be read there with the text that belongs to it
	const float Bright = std::clamp((Brightness(Back) - 0.2f) / 0.3f, 0.0f, 1.0f);
	const float Factor = mix(s_aaFactors[Style][Bottom], Bottom ? 0.9f : 1.0f, Bright);
	return ColorRGBA(std::min(Back.r * Factor, 1.0f), std::min(Back.g * Factor, 1.0f), std::min(Back.b * Factor, 1.0f), 1.0f);
}

ColorRGBA Background(bool Bottom)
{
	if(!gs_Theme.m_Active)
		return Bottom ? STheme().m_Background : ColorRGBA(0.015f, 0.015f, 0.02f, 1.0f);
	return StyleBackground(gs_Theme.m_Style, Bottom);
}

ColorRGBA Ink()
{
	const ColorRGBA Dark(0.06f, 0.06f, 0.08f, 1.0f);
	// not a pure white, that would get the color of the text
	return gs_Theme.m_Active && Brightness(gs_Theme.m_Accent) < 0.45f ? ColorRGBA(1.0f, 1.0f, 0.92f, 1.0f) : Dark;
}

ColorRGBA SelectedText()
{
	if(!gs_Theme.m_Active || gs_Theme.m_Style != STYLE_LINE)
		return Ink();
	// brighter if it could not be read on the panels otherwise
	const float Missing = Brightness(gs_Theme.m_Panel) < 0.4f ? std::clamp(0.45f - Brightness(gs_Theme.m_Accent), 0.0f, 0.45f) : 0.0f;
	return ColorRGBA(mix(gs_Theme.m_Accent.r, 1.0f, Missing), mix(gs_Theme.m_Accent.g, 1.0f, Missing), mix(gs_Theme.m_Accent.b, 1.0f, Missing), 1.0f);
}

// Panels of the flat style are brighter than the background, unless they have a color of their own
static ColorRGBA FlatPanel(float Alpha)
{
	const ColorRGBA &Back = gs_Theme.m_Background, &Panel = gs_Theme.m_Panel;
	if(Brightness(Panel) > 0.004f)
		return Panel.WithAlpha(Alpha);
	return ColorRGBA(mix(Back.r, 1.0f, 0.045f), mix(Back.g, 1.0f, 0.045f), mix(Back.b, 1.0f, 0.05f), Alpha);
}

static void DrawLineBelow(const CUIRect &Rect, ColorRGBA Color, float Height)
{
	const CUIRect Line = {Rect.x, Rect.y + Rect.h - Height, Rect.w, Height};
	Line.DrawPlain(Color, IGraphics::CORNER_NONE, 0.0f);
}

void Draw(const CUIRect &Rect, ColorRGBA Color, int Corners, float Rounding)
{
	if(Color.a <= 0.0f)
		return;
	const float Light = Brightness(Color);
	const bool Gray = Grayness(Color) > 0.5f;
	const bool Small = Rect.w < 8.0f || Rect.h < 8.0f;
	const bool Panel = Gray && Light < 0.25f && (Rect.h > 40.0f || Rect.w > 800.0f) && Corners != IGraphics::CORNER_NONE;
	const bool Element = Gray && Light > 0.55f && Color.a < 0.35f && !Small;
	const bool Value = Gray && Light > 0.2f && Color.a >= 0.35f && Color.a < 0.7f && !Small; // the filled part of a slider
	const bool Solid = Gray && Light > 0.55f && Color.a >= 0.7f && !Small;
	const bool Large = Rect.h > 44.0f;
	Color = Map(Color);

	switch(gs_Theme.m_Style)
	{
	case STYLE_FLAT:
		Rounding = std::min(Rounding, 3.0f);
		if(Panel)
			Color = FlatPanel(std::min(Color.a * 1.7f, 1.0f));
		break;
	case STYLE_OUTLINE:
		if(Panel)
		{
			Rounding = std::min(Rounding, 10.0f);
			Rect.DrawFrame(gs_Theme.m_Accent.WithAlpha(0.13f * std::min(Color.a * 2.0f, 1.0f)), Rounding);
			Color.a = gs_Theme.m_OverGame ? std::max(Color.a, 0.82f) : Color.a * 0.5f;
		}
		else if(Element && Corners == IGraphics::CORNER_ALL)
		{
			// brighter below the mouse
			Rect.DrawFrame(Color.WithAlpha(std::min(Color.a * 2.2f, 0.8f)), Rounding);
			Color.a = std::max(Color.a - 0.12f, 0.0f) * 0.8f;
			if(Color.a <= 0.0f)
				return;
		}
		break;
	case STYLE_LINE:
		Rounding = std::min(Rounding, 3.0f);
		if(Panel)
			Color.a = gs_Theme.m_OverGame ? std::max(Color.a, 0.82f) : Color.a * 0.35f;
		else if(Element && Rect.w < 24.0f)
		{
			Rect.DrawFrame(Color.WithAlpha(std::min(Color.a * 2.2f, 0.8f)), Rounding);
			return;
		}
		else if(Element && Large)
			Color.a *= 0.5f;
		else if(Element)
		{
			DrawLineBelow(Rect, Color.WithAlpha(std::clamp(Color.a + (Color.a - 0.1f) * 5.0f, Color.a, 0.8f)), 1.0f);
			Color.a = std::max(Color.a - 0.12f, 0.0f) * 0.6f;
			if(Color.a <= 0.0f)
				return;
		}
		else if(Value && !Large)
		{
			DrawLineBelow(Rect, Color.WithAlpha(0.95f), 2.0f);
			Color.a *= 0.18f;
		}
		else if(Solid && Rect.w > 24.0f && !Large)
		{
			Rect.DrawPlain(Color.WithAlpha(Color.a * 0.08f), Corners, Rounding);
			DrawLineBelow(Rect, Color, 2.0f);
			return;
		}
		break;
	default:
		break;
	}
	Rect.DrawPlain(Color, Corners, Rounding);
}

void DrawCard(const CUIRect &Rect, ColorRGBA Border, ColorRGBA Color, float Rounding)
{
	CUIRect Inner;
	Rect.Margin(1.0f, &Inner);
	Border = Map(Border);
	const bool Gray = Grayness(Color) > 0.5f;
	Color = Map(Color);
	switch(Style())
	{
	case STYLE_FLAT:
		Rect.DrawPlain(Gray ? FlatPanel(Color.a) : Color, IGraphics::CORNER_ALL, 3.0f);
		return;
	case STYLE_OUTLINE:
		Rect.DrawPlain(Color, IGraphics::CORNER_ALL, 10.0f);
		Rect.DrawFrame(Border.WithAlpha(std::min(Border.a * 2.0f, 0.6f)), 10.0f);
		return;
	case STYLE_LINE:
	{
		Rect.DrawPlain(Color, IGraphics::CORNER_ALL, 3.0f);
		const CUIRect Line = {Rect.x, Rect.y, Rect.w, 2.0f};
		Line.DrawPlain(Border.WithAlpha(0.9f), IGraphics::CORNER_NONE, 0.0f);
		return;
	}
	default:
		Rect.DrawPlain(Border, IGraphics::CORNER_ALL, Rounding);
		Inner.DrawPlain(Color, IGraphics::CORNER_ALL, Rounding - 1.0f);
	}
}

void DrawPreview(const CUIRect &Rect, int Style)
{
	const STheme Before = gs_Theme;
	gs_Theme.m_Active = true;
	gs_Theme.m_Style = Style;
	const ColorRGBA Top = StyleBackground(Style, false), Bottom = StyleBackground(Style, true);
	Rect.DrawPlain(ColorRGBA((Top.r + Bottom.r) / 2.0f, (Top.g + Bottom.g) / 2.0f, (Top.b + Bottom.b) / 2.0f, 1.0f), IGraphics::CORNER_ALL, 5.0f);
	CUIRect Page;
	Rect.Margin(5.0f, &Page);
	// tabs, the second one is selected, and a page with two rows
	CUIRect Tabs;
	Page.HSplitTop(13.0f, &Tabs, &Page);
	Page.HSplitTop(4.0f, nullptr, &Page);
	const float TabW = (Tabs.w - 6.0f) / 3.0f;
	for(int i = 0; i < 3; ++i)
	{
		const CUIRect Tab = {Tabs.x + i * (TabW + 3.0f), Tabs.y, TabW, Tabs.h};
		Draw(Tab, ColorRGBA(1.0f, 1.0f, 1.0f, i == 1 ? 0.92f : 0.12f), IGraphics::CORNER_ALL, Tab.h / 2.0f);
	}
	Draw(Page, ColorRGBA(0.02f, 0.02f, 0.03f, 0.55f), IGraphics::CORNER_ALL, 6.0f);
	Page.Margin(4.0f, &Page);
	for(int i = 0; i < 2; ++i)
	{
		const CUIRect Row = {Page.x, Page.y + i * (Page.h + 3.0f) / 2.0f, Page.w * (i == 0 ? 1.0f : 0.62f), (Page.h - 3.0f) / 2.0f};
		Draw(Row, ColorRGBA(1.0f, 1.0f, 1.0f, 0.12f), IGraphics::CORNER_ALL, Row.h / 2.0f);
	}
	gs_Theme = Before;
}
}
