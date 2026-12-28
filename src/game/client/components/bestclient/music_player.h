/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_MUSIC_PLAYER_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_MUSIC_PLAYER_H

#include <engine/console.h>

#include <game/client/component.h>
#include <game/client/ui_rect.h>

#include <memory>

class ITextRender;

float MusicPlayerLegacyHudAnchorOffsetCanvasX(ITextRender *pTextRender, int LayoutScale, float HudWidth, float TextScale, bool *pOutReady);

class CMusicPlayer : public CComponent
{
public:
	struct SHudReservation
	{
		CUIRect m_Rect{};
		bool m_Visible = false;
		bool m_Active = false;
		float m_PushAmount = 0.0f;
	};

	CMusicPlayer();
	~CMusicPlayer() override;

	int Sizeof() const override { return sizeof(*this); }

	void OnConsoleInit() override;
	void OnReset() override;
	void OnUpdate() override;
	void OnRender() override;
	void OnShutdown() override;
	void OnWindowResize() override;

	SHudReservation HudReservation() const;
	vec2 GetHudPushOffsetForRect(const CUIRect &Rect, float CanvasWidth, float CanvasHeight, float Padding = 0.0f) const;
	CUIRect GetHudEditorRect(bool ForcePreview = false) const;
	void RenderHudEditor(bool ForcePreview);
	// Freedom: track, previous / play / next, a time and a volume slider (the scoreboard with the cursor)
	bool RenderScoreboardControls(CUIRect View);

private:
	class CImpl;
	std::unique_ptr<CImpl> m_pImpl;

	void RenderMusicPlayer(bool ForcePreview);
	void EnsureImpl();

	// Freedom: fc_music_next and fc_music_prev, for binds
	static void ConMusicNext(IConsole::IResult *pResult, void *pUserData);
	static void ConMusicPrev(IConsole::IResult *pResult, void *pUserData);

	// Freedom: scoreboard controls
	char m_SeekSliderId = 0;
	char m_VolumeSliderId = 0;
	float m_SeekDragValue = -1.0f;
	float m_ShownVolume = -1.0f;
	int64_t m_VolumeHoldUntil = 0;
	int64_t m_LastVolumeSend = 0;
	int m_HudDrag = 0; // Freedom: the expanded HUD player's slider being dragged: 1 time, 2 volume
};

#endif
