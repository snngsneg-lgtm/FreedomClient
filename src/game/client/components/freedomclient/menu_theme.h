#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_MENU_THEME_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_MENU_THEME_H

#include <base/color.h>

class CUIRect;
class ITextRender;

// Freedom: colors and styles of the redesigned menu. Everything in it is drawn in shades of gray from black (panels) to
// white (buttons, what is selected): these are turned into the colors of the user where the boxes are drawn, so that all
// pages follow. The usual colors with the usual style cost nothing, everything is drawn as before then.
namespace MenuTheme
{
enum
{
	STYLE_GLASS = 0, // translucent pills, lights and dust behind them
	STYLE_FLAT, // plain brighter areas with nearly sharp corners
	STYLE_OUTLINE, // thin frames and nothing in them
	STYLE_LINE, // only text with thin lines below
	NUM_STYLES,
};

// The theme applies as long as one of these is there (the menu, its popups and tooltips), nothing else is changed by it
class CScope
{
public:
	// OverGame: the game is behind the menu instead of its background
	explicit CScope(ITextRender *pTextRender, bool OverGame = false);
	~CScope();
	CScope(const CScope &Other) = delete;
	CScope &operator=(const CScope &Other) = delete;

private:
	ITextRender *m_pTextRender;
	bool m_WasActive;
	bool m_WasOverGame;
};
// For what shows a color itself, like the buttons of the color pickers
class CPause
{
public:
	CPause();
	~CPause();
	CPause(const CPause &Other) = delete;
	CPause &operator=(const CPause &Other) = delete;

private:
	bool m_WasActive;
};

bool IsActive();
int Style();
bool HasUsualColors();
void SetUsualColors();
unsigned Hash(); // different when something was changed

ColorRGBA Map(ColorRGBA Color); // a shade of gray in the colors of the theme, other colors stay
ColorRGBA Background(bool Bottom); // it goes from one color at the top to another at the bottom
ColorRGBA SelectedText(); // text on the white boxes of what is selected
ColorRGBA Ink(); // the same for small boxes, which are filled in all styles

// instead of the plain box
void Draw(const CUIRect &Rect, ColorRGBA Color, int Corners, float Rounding);
// a box above the others, with a border
void DrawCard(const CUIRect &Rect, ColorRGBA Border, ColorRGBA Color, float Rounding);
// a little menu in this style
void DrawPreview(const CUIRect &Rect, int Style);
}

#endif
