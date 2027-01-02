#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FRAME_BLUR_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FRAME_BLUR_H

#include <engine/graphics.h>

#include <game/client/component.h>

// Freedom: motion blur. Blends what was seen here a moment ago over what is drawn so far, and remembers the result.
// Its place among the components says what gets blurred:
// LAYER_BACKGROUND right after the background of the map: only the background flows (fc_bg_smooth),
// LAYER_WORLD before the HUD: the whole game, but the HUD, the chat and the menus stay sharp (fc_motion_blur).
class CFrameBlur : public CComponent
{
public:
	enum ELayer
	{
		LAYER_BACKGROUND = 0,
		LAYER_WORLD,
	};
	CFrameBlur(ELayer Layer) :
		m_Layer(Layer) {}
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
	void OnShutdown() override;
	void OnWindowResize() override;
	void OnMapLoad() override { m_HistoryValid = false; }

private:
	ELayer m_Layer;
	IGraphics::CTextureHandle m_History; // the picture that was seen
	int m_Width = 0;
	int m_Height = 0;
	bool m_HistoryValid = false;
	int64_t m_HistoryTime = 0;

	int Strength() const;
	void Free();
};

#endif
