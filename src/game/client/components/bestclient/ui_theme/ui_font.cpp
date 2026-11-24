#include "ui_font.h"

#include <base/str.h>

#include <engine/editor.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>

namespace FreedomUiFont
{
	const char *BetterFontFace(ITextRender *pTextRender)
	{
		if(!pTextRender)
			return nullptr;
		// The exact face name depends on how FreeType reads the font, match by family prefix
		for(const std::string &Face : *pTextRender->GetCustomFaces())
		{
			if(str_startswith_nocase(Face.c_str(), "Cyrene"))
				return Face.c_str();
		}
		return nullptr;
	}

	bool BetterFontEnabled()
	{
		return g_Config.m_BcMenuUiStyle != 0 && g_Config.m_BcMenuUiBetterFont != 0;
	}

	void Apply(ITextRender *pTextRender)
	{
		if(!pTextRender)
			return;
		const char *pBetterFace = BetterFontEnabled() ? BetterFontFace(pTextRender) : nullptr;
		pTextRender->SetCustomFace(pBetterFace ? pBetterFace : g_Config.m_TcCustomFont);
	}

	void Refresh(CGameClient *pGameClient)
	{
		if(!pGameClient)
			return;
		Apply(pGameClient->TextRender());
		// Attempt to reset all the text containers
		pGameClient->TextRender()->OnPreWindowResize();
		pGameClient->OnWindowResize();
		if(pGameClient->Editor())
			pGameClient->Editor()->OnWindowResize();
		pGameClient->TextRender()->OnWindowResize();
		pGameClient->m_MapImages.SetTextureScale(101);
		pGameClient->m_MapImages.SetTextureScale(g_Config.m_ClTextEntitiesSize);
	}
}
