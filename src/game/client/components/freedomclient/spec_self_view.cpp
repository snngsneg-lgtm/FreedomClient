#include "spec_self_view.h"

#include <base/time.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/animstate.h>
#include <game/client/gameclient.h>
#include <game/client/render.h>

#include <algorithm>
#include <cmath>

void CSpecSelfView::OnReset()
{
	m_ShowAllSent = false; // the server forgets /showall with the connection
	m_ShowAllChangeTime = 0;
}

void CSpecSelfView::UpdateShowAll(bool Wanted)
{
	if(Wanted == m_ShowAllSent)
		return;
	// at most one change a second: no chat spam while the state flickers
	const int64_t Now = time_get();
	if(m_ShowAllChangeTime != 0 && Now - m_ShowAllChangeTime < time_freq())
		return;
	GameClient()->m_Chat.SendChat(0, Wanted ? "/showall 1" : "/showall 0");
	m_ShowAllSent = Wanted;
	m_ShowAllChangeTime = Now;
}

void CSpecSelfView::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		m_ShowAllSent = false;
		return;
	}

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	const bool Spectating = GameClient()->m_Snap.m_SpecInfo.m_Active;
	// the own tee: a paused character, or (in /spec on some servers) only its position as a "spec char"
	const bool HasLocal = LocalId >= 0 && LocalId < MAX_CLIENTS;
	const bool CharacterShown = HasLocal && GameClient()->m_Snap.m_aCharacters[LocalId].m_Active;
	const bool SpecCharShown = HasLocal && !CharacterShown && GameClient()->m_aClients[LocalId].m_SpecCharPresent;
	const bool Shown = g_Config.m_FcSpecSelfView && Spectating && (CharacterShown || SpecCharShown) && GameClient()->m_Snap.m_SpecInfo.m_SpectatorId != LocalId;
	UpdateShowAll(Shown && g_Config.m_FcSpecSelfViewShowAll);
	if(!Shown)
		return;

	// the square in window pixels
	const int ScreenW = Graphics()->ScreenWidth();
	const int ScreenH = Graphics()->ScreenHeight();
	const int Size = std::max(32, (int)std::round(ScreenH * g_Config.m_FcSpecSelfViewSize / 100.0f));
	const int Margin = std::max(4, (int)std::round(ScreenH * 0.012f));
	const int Corner = std::clamp(g_Config.m_FcSpecSelfViewCorner, 0, 3);
	const int ViewX = (Corner == 0 || Corner == 2) ? Margin : ScreenW - Margin - Size;
	const int ViewY = (Corner == 0 || Corner == 1) ? Margin : ScreenH - Margin - Size;

	// a camera like the game's (same aspect, also a custom aspect ratio) that puts the own tee in the
	// middle of the square and shows fc_spec_self_view_zoom % of a normal view height in it
	const vec2 TeePos = CharacterShown ? GameClient()->m_aClients[LocalId].m_RenderPos : GameClient()->m_aClients[LocalId].m_SpecChar;
	float BaseW = 1.0f, BaseH = 1.0f;
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), 1.0f, &BaseW, &BaseH);
	const float ViewHeight = BaseH * g_Config.m_FcSpecSelfViewZoom / 100.0f; // world units in the square, vertically
	const float CamZoom = ViewHeight * ScreenH / (float)Size / BaseH;
	const vec2 CamSize = vec2(BaseW, BaseH) * CamZoom; // the world rect of the whole window
	const vec2 Scale = vec2(ScreenW / CamSize.x, ScreenH / CamSize.y); // pixels per world unit
	const vec2 TopLeft = TeePos - vec2((ViewX + Size * 0.5f) / Scale.x, (ViewY + Size * 0.5f) / Scale.y);
	const CScreenRect CamRect(TopLeft, TopLeft + CamSize);
	const vec2 CamCenter = TopLeft + CamSize * 0.5f;

	const CScreenRect PreviousScreen = Graphics()->GetScreen();
	const float Border = std::max(2.0f, ScreenH * 0.002f);

	// frame and an empty background (maps without background layers)
	Graphics()->MapScreen(CScreenRect(0.0f, 0.0f, (float)ScreenW, (float)ScreenH));
	Graphics()->DrawRect(ViewX - Border, ViewY - Border, Size + Border * 2.0f, Size + Border * 2.0f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.85f), IGraphics::CORNER_ALL, Border * 2.0f);
	Graphics()->DrawRect(ViewX, ViewY, Size, Size, ColorRGBA(0.12f, 0.13f, 0.16f, 1.0f), IGraphics::CORNER_NONE, 0.0f);

	// the map behind, then what moves (items, players), then the map in front, like the game view
	GameClient()->m_MapLayersBackground.RenderInViewport(CamCenter, CamZoom, ViewX, ViewY, Size, Size);

	Graphics()->MapScreen(CamRect);
	Graphics()->ClipEnable(ViewX, ViewY, Size, Size);
	GameClient()->m_Items.OnRender();
	GameClient()->m_Players.OnRender();
	if(SpecCharShown)
	{
		// only the position is known: the own tee standing there (the game shows a spectator mark)
		CTeeRenderInfo RenderInfo = GameClient()->m_aClients[LocalId].m_RenderInfo;
		RenderTools()->RenderTee(CAnimState::GetIdle(), &RenderInfo, EMOTE_NORMAL, vec2(1.0f, 0.0f), TeePos, 1.0f);
	}
	Graphics()->ClipDisable();

	GameClient()->m_MapLayersForeground.RenderInViewport(CamCenter, CamZoom, ViewX, ViewY, Size, Size);

	Graphics()->MapScreen(PreviousScreen);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}
