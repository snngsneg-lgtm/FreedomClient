#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FALLING_FX_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FALLING_FX_H

#include <base/color.h>
#include <base/vmath.h>

#include <engine/graphics.h>

#include <game/client/component.h>

#include <vector>

// Freedom: "Осадки" (fc_fx): snow, autumn leaves or bottles of vodka fall in the game world around the
// camera. They do not fall through blocks: they land on them, lie there fc_fx_lie_time seconds and
// then go away with a little animation (snow melts, leaves curl up and fade, bottles sink and fade).
// Everything but the snowflake (the game's own sprite) is drawn from shapes, no images needed.
// Better snowflakes (fc_fx_better_snow): soft glowing dots of a few sizes (a texture made at runtime).
// Rain (fc_fx_type 4): thin slanted streaks, fast, that splash into small drops on the blocks and the tees.
class CFallingFx : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
	void OnReset() override;
	void OnMapLoad() override;
	void OnShutdown() override;
	// the screen the tees are drawn in this frame (set by CPlayers): the particles use exactly it
	void SetWorldScreen(const CScreenRect &Screen)
	{
		m_WorldScreen = Screen;
		m_HasWorldScreen = true;
	}

	enum
	{
		TYPE_SNOW = 0,
		TYPE_LEAVES,
		TYPE_BOTTLES,
		TYPE_ALL,
		TYPE_RAIN,
	};

private:
	enum
	{
		KIND_SNOW = 0,
		KIND_LEAF,
		KIND_BOTTLE,
		KIND_RAIN,
		NUM_FALLING_KINDS,
		KIND_SPLASH = NUM_FALLING_KINDS, // a drop of a rain splash (m_LyingTime: its age)
	};
	struct SParticle
	{
		int m_Kind;
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Size;
		float m_Rot;
		float m_RotSpeed;
		float m_Phase; // sway and flip
		float m_Rest; // from the center down to where it touches the ground
		bool m_Lying;
		float m_LyingTime;
		ColorRGBA m_Color;
		// landing: from the falling pose to the lying pose in a moment, not at once
		float m_LandRot0;
		float m_LandRot1;
		float m_LandFlip0;
		float m_LandY0; // where it was drawn when it touched down
		bool m_Passing; // going through a block (it did not stay on top of it)
		float m_Show; // 0 inside a block, 1 in the open (fades between)
		bool m_CanHitTee; // stays on a tee it falls on (most do)
		int m_OnTee; // lying on this player (-1: on a block)
		vec2 m_TeeOffset; // from the center of that tee
		bool m_Dead; // a rain drop that splashed
	};
	CScreenRect m_WorldScreen = CScreenRect(0.0f, 0.0f, 1.0f, 1.0f);
	bool m_HasWorldScreen = false;
	std::vector<SParticle> m_vParticles;
	float m_aSpawnCredit[NUM_FALLING_KINDS] = {};
	IGraphics::CTextureHandle m_SoftFlakeTexture;
	void Splash(vec2 Pos, vec2 Vel);
	float m_Time = 0.0f;
	float m_Scale = 1.0f; // fc_fx_size
	void UpdateScale();

	void Spawn(int Kind, float Left, float Right, float YMin, float YMax);
	// the camera moved: the newly seen part of the picture gets its share at once
	void FillArea(const float *pRates, float SpawnWidth, float x0, float x1, float y0, float y1);
	bool m_HasLastView = false;
	vec2 m_LastViewPos = vec2(0.0f, 0.0f);
	void Update(float Delta, float Bottom, float ViewTop, float ViewH);
	void Settle(SParticle &P, vec2 At, float Surface);
	void RenderSnow(const SParticle &P, float Alpha, vec2 Scale, float Land);
	void RenderSoftSnow(const SParticle &P, float Alpha, float Scale, float Land);
	void RenderLeaf(const SParticle &P, float Alpha, float Shrink);
	void RenderBottle(const SParticle &P, float Alpha);
};

#endif
