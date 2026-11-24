// UI font for the BestClient "Better UI" style.
// BestClient uses "ActayWide Bold"; Freedom Client uses Cyrene Regular Advanced
// (data/tclient/fonts/Cyrene-Regular-Advanced.otf) instead.
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_UI_THEME_UI_FONT_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_UI_THEME_UI_FONT_H

class ITextRender;
class CGameClient;

namespace FreedomUiFont
{
	// Face name of the bundled UI font, or nullptr if it was not loaded
	const char *BetterFontFace(ITextRender *pTextRender);
	// Whether the better UI font is enabled in the settings
	bool BetterFontEnabled();
	// Sets the better UI font, or the regular TClient custom font when disabled
	void Apply(ITextRender *pTextRender);
	// Apply() and rebuild all cached text
	void Refresh(CGameClient *pGameClient);
}

#endif
