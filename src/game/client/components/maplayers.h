/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_MAPLAYERS_H
#define GAME_CLIENT_COMPONENTS_MAPLAYERS_H

#include <game/client/component.h>
#include <game/client/components/envelope_state.h>
#include <game/map/map_renderer.h>

class CCamera;
class CLayers;
class CMapImages;
class ColorRGBA;

class CMapLayers : public CComponent
{
	// TClient
	friend class CScriptRunner;
	friend class COutlines;

	friend class CBackground;
	friend class CMenuBackground;

	CLayers *m_pLayers;
	CMapImages *m_pImages;
	ERenderType m_Type;
	bool m_OnlineOnly;

public:
	CMapLayers(ERenderType Type, bool OnlineOnly = true);
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnRender() override;
	void OnMapLoad() override;

	virtual CCamera *GetCurCamera();

	CEnvelopeState &EnvEvaluator() { return m_EnvEvaluator; }

	// bestclient: render the map design (no entities) of the world rect [WorldMin, WorldMax]
	// into the pixel rect (ViewportX, ViewportY, ViewportW, ViewportH) of the screen
	void RenderFlatDesignTiles(vec2 WorldMin, vec2 WorldMax, int ViewportX, int ViewportY, int ViewportW, int ViewportH, float Alpha);
	// Freedom: the layers like in the game (quads, entities) seen by a camera at Center with Zoom, clipped to the viewport rect (window pixels)
	void RenderInViewport(vec2 Center, float Zoom, int ViewportX, int ViewportY, int ViewportW, int ViewportH);

private:
	CRenderLayerParams m_Params;
	CMapRenderer m_MapRenderer;
	CEnvelopeState m_EnvEvaluator;
};

#endif
