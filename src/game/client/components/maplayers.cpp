/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "maplayers.h"

#include <engine/map.h>

#include <game/client/gameclient.h>
#include <game/localization.h>

CMapLayers::CMapLayers(ERenderType Type, bool OnlineOnly)
{
	m_Type = Type;
	m_OnlineOnly = OnlineOnly;

	// static parameters for ingame rendering
	m_Params.m_RenderType = m_Type;
	m_Params.m_RenderInvalidTiles = false;
	m_Params.m_TileAndQuadBuffering = true;
	m_Params.m_RenderTileBorder = true;
}

void CMapLayers::OnInit()
{
	m_pLayers = Layers();
	m_pImages = &GameClient()->m_MapImages;
	m_MapRenderer.Clear();
}

CCamera *CMapLayers::GetCurCamera()
{
	return &GameClient()->m_Camera;
}

void CMapLayers::OnMapLoad()
{
	char aCaption[64 + MAX_MAP_LENGTH];
	str_format(aCaption, sizeof(aCaption), "%s: %s", Localize("Loading map"), m_pLayers->Map()->BaseName());

	FCallbackMapRendererInit ProgressBarCallback = [&](int GroupId, int NumGroups, int LayerId, int NumLayers) {
		GameClient()->m_Menus.RenderLoadingDirect(aCaption, Localize("Initializing layers"), std::make_optional((GroupId + (float)LayerId / NumLayers) / (float)NumGroups));
	};

	// can't do that in CMapLayers::OnInit, because some of this interfaces are not available yet
	m_MapRenderer.OnInit(Graphics(), TextRender(), RenderMap());

	m_EnvEvaluator = CEnvelopeState(m_pLayers->Map(), m_OnlineOnly);
	m_EnvEvaluator.OnInterfacesInit(GameClient());
	m_MapRenderer.Load(m_Type, m_pLayers, m_pImages, &m_EnvEvaluator, ProgressBarCallback);
}

void CMapLayers::OnRender()
{
	if(m_OnlineOnly && Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	// dynamic parameters for ingame rendering
	m_Params.m_EntityOverlayVal = m_Type == RENDERTYPE_FULL_DESIGN ? 0 : g_Config.m_ClOverlayEntities;
	m_Params.m_Center = GetCurCamera()->m_Center;
	m_Params.m_Zoom = GetCurCamera()->m_Zoom;
	m_Params.m_RenderText = g_Config.m_ClTextEntities;
	m_Params.m_DebugRenderGroupClips = g_Config.m_DbgRenderGroupClips;
	m_Params.m_DebugRenderQuadClips = g_Config.m_DbgRenderQuadClips;
	m_Params.m_DebugRenderClusterClips = g_Config.m_DbgRenderClusterClips;
	m_Params.m_DebugRenderTileClips = g_Config.m_DbgRenderTileClips;
	m_Params.m_DisableQuads = GameClient()->m_Optimizer.DisableQuads();
	m_Params.m_FpsFogEnabled = GameClient()->m_Optimizer.FpsFogEnabled();
	m_Params.m_FpsFogCullMapTiles = GameClient()->m_Optimizer.CullMapTiles();
	GameClient()->m_Optimizer.FpsFogHalfExtents(m_Params.m_FpsFogHalfW, m_Params.m_FpsFogHalfH);
	m_Params.m_HideScenery = m_Type == RENDERTYPE_BACKGROUND && GameClient()->m_MapBackdrop.HidesMapBackground(); // Freedom

	m_MapRenderer.Render(m_Params);
}

void CMapLayers::RenderInViewport(vec2 Center, float Zoom, int ViewportX, int ViewportY, int ViewportW, int ViewportH)
{
	if(ViewportW <= 0 || ViewportH <= 0 || Zoom <= 0.0f)
		return;
	CRenderLayerParams Params = m_Params; // the values of this frame (entities overlay, text, ...)
	Params.m_Center = Center;
	Params.m_Zoom = Zoom;
	Params.m_FpsFogEnabled = false;
	Params.m_FpsFogCullMapTiles = false;
	Params.m_DebugRenderGroupClips = false;
	Params.m_DebugRenderQuadClips = false;
	Params.m_DebugRenderClusterClips = false;
	Params.m_DebugRenderTileClips = false;
	Params.m_OuterClip = true;
	Params.m_aOuterClip[0] = ViewportX;
	Params.m_aOuterClip[1] = ViewportY;
	Params.m_aOuterClip[2] = ViewportW;
	Params.m_aOuterClip[3] = ViewportH;

	const CScreenRect PreviousScreen = Graphics()->GetScreen();
	Graphics()->BlendNormal();
	Graphics()->WrapNormal();
	m_MapRenderer.Render(Params);
	Graphics()->ClipDisable();
	Graphics()->MapScreen(PreviousScreen);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

// bestclient: used by the minimap to draw the map design inside its rectangle
void CMapLayers::RenderFlatDesignTiles(vec2 WorldMin, vec2 WorldMax, int ViewportX, int ViewportY, int ViewportW, int ViewportH, float Alpha)
{
	if(Alpha <= 0.0f || ViewportW <= 0 || ViewportH <= 0 || !Graphics()->IsTileBufferingEnabled())
		return;
	const float SpanX = WorldMax.x - WorldMin.x;
	const float SpanY = WorldMax.y - WorldMin.y;
	if(SpanX <= 0.0f || SpanY <= 0.0f)
		return;

	// the layer groups map the whole window, so find the world rect that puts
	// [WorldMin, WorldMax] exactly onto the viewport rect
	const float WorldPerPixelX = SpanX / (float)ViewportW;
	const float WorldPerPixelY = SpanY / (float)ViewportH;
	const float FullW = Graphics()->ScreenWidth() * WorldPerPixelX;
	const float FullH = Graphics()->ScreenHeight() * WorldPerPixelY;
	const float Left = WorldMin.x - ViewportX * WorldPerPixelX;
	const float Top = WorldMin.y - ViewportY * WorldPerPixelY;
	float BaseW = 1.0f, BaseH = 1.0f;
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), 1.0f, &BaseW, &BaseH);
	const float Zoom = BaseW > 0.0f ? FullW / BaseW : 1.0f;
	if(Zoom <= 0.0f)
		return;

	CRenderLayerParams Params = m_Params;
	Params.m_EntityOverlayVal = 0;
	Params.m_Center = vec2(Left + FullW * 0.5f, Top + FullH * 0.5f);
	Params.m_Zoom = Zoom;
	Params.m_RenderText = false;
	Params.m_RenderTileBorder = false;
	Params.m_TileAndQuadBuffering = true;
	Params.m_FpsFogEnabled = false;
	Params.m_FpsFogCullMapTiles = false;
	Params.m_DebugRenderGroupClips = false;
	Params.m_DebugRenderQuadClips = false;
	Params.m_DebugRenderClusterClips = false;
	Params.m_DebugRenderTileClips = false;
	Params.m_ExtraAlpha = Alpha;
	Params.m_OuterClip = true;
	Params.m_aOuterClip[0] = ViewportX;
	Params.m_aOuterClip[1] = ViewportY;
	Params.m_aOuterClip[2] = ViewportW;
	Params.m_aOuterClip[3] = ViewportH;

	const CScreenRect PreviousScreen = Graphics()->GetScreen();
	Graphics()->BlendNormal();
	Graphics()->WrapNormal();
	m_MapRenderer.Render(Params);
	Graphics()->ClipDisable();
	Graphics()->MapScreen(PreviousScreen);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}
