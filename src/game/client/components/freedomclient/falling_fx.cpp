#include "falling_fx.h"

#include <base/math.h>
#include <base/str.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/collision.h>

#include <algorithm>
#include <initializer_list>
#include <cmath>

static constexpr int MAX_PARTICLES = 700;
static constexpr float FADE_TIME = 1.4f;
static constexpr float LAND_TIME = 0.65f; // from the falling pose to the lying one

// soft start and soft stop
static float SmoothStep(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}
// still moving when it touches down, then it settles without a jolt
static float SettleOf(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return 1.0f - std::pow(1.0f - t, 4.0f);
}

// autumn leaves: orange, red, yellow, brown, a late green
static const ColorRGBA gs_aLeafColors[] = {
	ColorRGBA(0.95f, 0.55f, 0.12f, 1.0f),
	ColorRGBA(0.85f, 0.22f, 0.10f, 1.0f),
	ColorRGBA(0.98f, 0.80f, 0.20f, 1.0f),
	ColorRGBA(0.62f, 0.36f, 0.16f, 1.0f),
	ColorRGBA(0.55f, 0.65f, 0.20f, 1.0f),
	ColorRGBA(0.90f, 0.40f, 0.15f, 1.0f),
};

void CFallingFx::OnReset()
{
	m_vParticles.clear();
	m_HasLastView = false;
}

void CFallingFx::OnMapLoad()
{
	m_vParticles.clear();
	m_HasLastView = false;
}

void CFallingFx::Spawn(int Kind, float Left, float Right, float YMin, float YMax)
{
	if((int)m_vParticles.size() >= MAX_PARTICLES)
		return;
	SParticle P;
	P.m_Kind = Kind;
	P.m_Pos = vec2(mix(Left, Right, random_float()), mix(YMin, YMax, random_float()));
	const bool InBlock = GameClient()->Collision()->CheckPoint(P.m_Pos);
	P.m_Phase = random_float() * 2.0f * pi;
	P.m_Rot = random_float() * 2.0f * pi;
	P.m_Lying = false;
	P.m_LyingTime = 0.0f;
	P.m_LandRot0 = P.m_LandRot1 = 0.0f;
	P.m_LandFlip0 = 1.0f;
	P.m_LandY0 = 0.0f;
	P.m_Passing = InBlock;
	P.m_Show = InBlock ? 0.0f : 1.0f;
	P.m_CanHitTee = random_float() < 0.85f;
	P.m_OnTee = -1;
	P.m_TeeOffset = vec2(0.0f, 0.0f);
	P.m_Color = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
	switch(Kind)
	{
	case KIND_SNOW:
		P.m_Size = 7.0f + random_float() * 8.0f;
		P.m_Vel = vec2(0.0f, 40.0f + random_float() * 35.0f);
		P.m_RotSpeed = (random_float() - 0.5f) * 2.0f;
		P.m_Rest = P.m_Size * 0.3f;
		break;
	case KIND_LEAF:
		P.m_Size = 22.0f + random_float() * 10.0f;
		P.m_Vel = vec2(0.0f, 55.0f);
		P.m_RotSpeed = 0.0f;
		P.m_Rest = P.m_Size * 0.2f;
		P.m_Color = gs_aLeafColors[(int)(random_float() * (float)std::size(gs_aLeafColors)) % (int)std::size(gs_aLeafColors)];
		break;
	default: // bottle
		P.m_Size = 34.0f + random_float() * 10.0f;
		P.m_Vel = vec2((random_float() - 0.5f) * 40.0f, 60.0f);
		P.m_RotSpeed = (random_float() - 0.5f) * 6.0f;
		P.m_Rest = P.m_Size * 0.17f;
		break;
	}
	m_vParticles.push_back(P);
}

void CFallingFx::FillArea(const float *pRates, float SpawnWidth, float x0, float x1, float y0, float y1)
{
	// steady state: as many per area as fall through it (rate / width / falling speed)
	static const float s_aFallSpeed[3] = {57.0f, 50.0f, 260.0f};
	const float Area = std::max(0.0f, x1 - x0) * std::max(0.0f, y1 - y0);
	for(int Kind = 0; Kind < 3; ++Kind)
	{
		if(pRates[Kind] <= 0.0f || SpawnWidth <= 0.0f)
			continue;
		const float Expected = pRates[Kind] / SpawnWidth / s_aFallSpeed[Kind] * Area;
		int Count = (int)Expected;
		if(random_float() < Expected - (float)Count)
			++Count;
		for(int i = 0; i < Count; ++i)
			Spawn(Kind, x0, x1, y0, y1);
	}
}

void CFallingFx::Update(float Delta, float Bottom, float ViewTop, float ViewH)
{
	// it goes through blocks and stays on some of them: rarely on the roofs high above the player,
	// mostly on the floors around him (so it reaches the tees in caves too)
	const float NearTop = GameClient()->m_Camera.m_Center.y - 6.0f * 32.0f;
	const auto StayChance = [&](float SurfaceY) {
		if(SurfaceY < ViewTop + ViewH * 0.1f)
			return 0.12f;
		return SurfaceY < NearTop ? 0.3f : 0.7f;
	};

	const CCollision *pCollision = GameClient()->Collision();
	const float Wind = 18.0f * std::sin(m_Time * 0.13f) + 8.0f * std::sin(m_Time * 0.37f);
	const float LieTime = (float)g_Config.m_FcFxLieTime;

	// the tees: it falls on their heads too
	constexpr float TeeRadius = 16.0f;
	int aTees[MAX_CLIENTS];
	int NumTees = 0;
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(!GameClient()->m_Snap.m_aCharacters[i].m_Active)
			continue;
		const vec2 TeePos = GameClient()->m_aClients[i].m_RenderPos;
		if(TeePos.y > ViewTop - 64.0f && TeePos.y < ViewTop + ViewH + 64.0f)
			aTees[NumTees++] = i;
	}

	for(SParticle &P : m_vParticles)
	{
		if(P.m_Lying)
		{
			P.m_LyingTime += Delta;
			if(P.m_OnTee >= 0)
			{
				if(!GameClient()->m_Snap.m_aCharacters[P.m_OnTee].m_Active)
				{
					P.m_OnTee = -1;
					P.m_LyingTime = std::max(P.m_LyingTime, LieTime);
				}
				else
				{
					const vec2 Shift = GameClient()->m_aClients[P.m_OnTee].m_RenderPos + P.m_TeeOffset - P.m_Pos;
					P.m_Pos += Shift;
					P.m_LandY0 += Shift.y;
				}
			}
			continue;
		}
		switch(P.m_Kind)
		{
		case KIND_SNOW:
			P.m_Vel.x = Wind * 0.6f + std::sin(m_Time * 1.3f + P.m_Phase) * 12.0f;
			P.m_Rot += P.m_RotSpeed * Delta;
			break;
		case KIND_LEAF:
			// it sways from side to side and flips over while it falls
			P.m_Phase += Delta * 2.2f;
			P.m_Vel.x = Wind + 38.0f * std::sin(m_Time * 1.6f + P.m_Phase);
			P.m_Vel.y = 50.0f + 22.0f * std::sin(P.m_Phase * 2.0f);
			P.m_Rot = 0.6f * std::sin(m_Time * 1.6f + P.m_Phase) + 0.3f;
			break;
		default:
			P.m_Vel.y = std::min(P.m_Vel.y + 520.0f * Delta, 430.0f);
			P.m_Rot += P.m_RotSpeed * Delta;
			break;
		}

		// in small steps: no block surface is missed
		const vec2 Move = P.m_Vel * Delta;
		const int Steps = std::max(1, (int)std::ceil(length(Move) / 10.0f));
		for(int Step = 0; Step < Steps; ++Step)
		{
			vec2 Next = P.m_Pos + Move / (float)Steps;
			if(!P.m_Passing && pCollision->CheckPoint(Next.x, P.m_Pos.y) && !pCollision->CheckPoint(P.m_Pos))
			{
				Next.x = P.m_Pos.x; // a wall: it slides down along it
				P.m_Vel.x = 0.0f;
			}
			const bool BottomInBlock = pCollision->CheckPoint(Next.x, Next.y + P.m_Rest);
			if(!BottomInBlock)
				P.m_Passing = false; // out in the open again
			else if(!P.m_Passing)
			{
				// touched the top of a block: it stays there, or it goes on through
				const float Top = (float)(round_to_int(Next.y + P.m_Rest) / 32) * 32.0f;
				if(random_float() >= StayChance(Top))
				{
					P.m_Passing = true;
					P.m_Pos = Next;
					continue;
				}
				Settle(P, Next, Top);
				break;
			}
			// on the head of a tee (the upper half of him)
			if(P.m_CanHitTee && !P.m_Passing)
			{
				const vec2 Foot = Next + vec2(0.0f, P.m_Rest);
				int HitTee = -1;
				vec2 Contact;
				for(int t = 0; t < NumTees; ++t)
				{
					const vec2 TeePos = GameClient()->m_aClients[aTees[t]].m_RenderPos;
					const vec2 d = Foot - TeePos;
					if(d.y < -3.0f && length(d) < TeeRadius)
					{
						HitTee = aTees[t];
						Contact = TeePos + normalize(d) * TeeRadius;
						break;
					}
				}
				if(HitTee >= 0)
				{
					Settle(P, vec2(Contact.x, Next.y), Contact.y);
					P.m_OnTee = HitTee;
					P.m_TeeOffset = P.m_Pos - GameClient()->m_aClients[HitTee].m_RenderPos;
					break;
				}
			}
			P.m_Pos = Next;
		}
		// inside a block it is not seen: it fades out into it and out of it again
		if(!P.m_Lying)
		{
			const float Target = pCollision->CheckPoint(P.m_Pos) ? 0.0f : 1.0f;
			P.m_Show += (Target - P.m_Show) * std::min(1.0f, Delta * 14.0f);
		}
	}

	// gone: melted away, fallen out of the picture, far from the camera
	const vec2 Center = GameClient()->m_Camera.m_Center;
	m_vParticles.erase(std::remove_if(m_vParticles.begin(), m_vParticles.end(), [&](const SParticle &P) {
		if(P.m_Lying)
			return P.m_LyingTime > LieTime + FADE_TIME;
		return P.m_Pos.y > Bottom + 200.0f || absolute(P.m_Pos.x - Center.x) > 3000.0f;
	}),
		m_vParticles.end());
}

// it touched down at At, on a surface at the height Surface: from the falling pose to the lying one
void CFallingFx::Settle(SParticle &P, vec2 At, float Surface)
{
	P.m_LandY0 = At.y;
	P.m_Lying = true;
	P.m_LyingTime = 0.0f;
	P.m_LandRot0 = std::fmod(P.m_Rot, 2.0f * pi);
	if(P.m_LandRot0 < 0.0f)
		P.m_LandRot0 += 2.0f * pi;
	P.m_LandFlip0 = std::cos(P.m_Phase);
	if(P.m_Kind == KIND_BOTTLE)
	{
		// it ends up on its side, the nearer one
		P.m_LandRot1 = absolute(P.m_LandRot0 - 0.5f * pi) < absolute(P.m_LandRot0 - 1.5f * pi) ? 0.5f * pi : 1.5f * pi;
		if(P.m_LandRot0 > 1.5f * pi && P.m_LandRot1 == 0.5f * pi)
			P.m_LandRot1 += 2.0f * pi;
		P.m_Rest = P.m_Size * 0.21f; // half the width of the bottle
	}
	else if(P.m_Kind == KIND_LEAF)
	{
		P.m_LandRot1 = (random_float() - 0.5f) * 0.7f;
		// the short way round
		while(P.m_LandRot1 - P.m_LandRot0 > pi)
			P.m_LandRot1 -= 2.0f * pi;
		while(P.m_LandRot0 - P.m_LandRot1 > pi)
			P.m_LandRot1 += 2.0f * pi;
		P.m_Rest = P.m_Size * 0.55f * 0.7f * 0.5f * 0.55f;
	}
	else
	{
		P.m_LandRot1 = P.m_LandRot0;
		P.m_Rest = P.m_Size * 0.12f;
	}
	P.m_Pos = vec2(At.x, Surface - P.m_Rest);
}

static vec2 Transform(vec2 Pos, float Rot, vec2 Local)
{
	// every quad of a particle has its rotation: sine and cosine only when it changes
	static float s_CachedRot = 1e9f, s_Cos = 1.0f, s_Sin = 0.0f;
	if(Rot != s_CachedRot)
	{
		s_CachedRot = Rot;
		s_Cos = std::cos(Rot);
		s_Sin = std::sin(Rot);
	}
	return Pos + vec2(Local.x * s_Cos - Local.y * s_Sin, Local.x * s_Sin + Local.y * s_Cos);
}

static void DrawQuad(IGraphics *pGraphics, vec2 Pos, float Rot, vec2 a, vec2 b, vec2 c, vec2 d, ColorRGBA ColorA, ColorRGBA ColorB, ColorRGBA ColorC, ColorRGBA ColorD)
{
	// a b top, c d bottom (local)
	pGraphics->SetColor4(ColorA, ColorB, ColorC, ColorD);
	const vec2 A = Transform(Pos, Rot, a), B = Transform(Pos, Rot, b), C = Transform(Pos, Rot, c), D = Transform(Pos, Rot, d);
	const IGraphics::CFreeformItem Item(A.x, A.y, B.x, B.y, C.x, C.y, D.x, D.y);
	pGraphics->QuadsDrawFreeform(&Item, 1);
}

static void DrawRect(IGraphics *pGraphics, vec2 Pos, float Rot, float x0, float y0, float x1, float y1, ColorRGBA Color)
{
	DrawQuad(pGraphics, Pos, Rot, vec2(x0, y0), vec2(x1, y0), vec2(x0, y1), vec2(x1, y1), Color, Color, Color, Color);
}

void CFallingFx::RenderSnow(const SParticle &P, float Alpha, vec2 Scale, float Land)
{
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.9f * Alpha);
	Graphics()->QuadsSetRotation(P.m_Rot);
	const float W = P.m_Size * Scale.x, H = P.m_Size * Scale.y;
	const float CenterY = P.m_Lying ? mix(P.m_LandY0, P.m_Pos.y + P.m_Rest - H / 2.0f, Land) : P.m_Pos.y;
	IGraphics::CQuadItem Item(P.m_Pos.x - W / 2.0f, CenterY - H / 2.0f, W, H);
	Graphics()->QuadsDraw(&Item, 1);
}

void CFallingFx::RenderLeaf(const SParticle &P, float Alpha, float Shrink)
{
	// a leaf along x: pointed at both ends, the stem on the left, a midrib and veins
	const float L = P.m_Size * Shrink;
	float Flip = P.m_Lying ? mix(P.m_LandFlip0, 0.7f, SmoothStep(P.m_LyingTime / LAND_TIME)) : std::cos(P.m_Phase);
	if(absolute(Flip) < 0.15f)
		Flip = Flip < 0.0f ? -0.15f : 0.15f;
	const float W = P.m_Size * 0.55f * Shrink * Flip;
	const ColorRGBA Base = P.m_Color;
	const ColorRGBA Light = ColorRGBA(std::min(Base.r * 1.12f, 1.0f), std::min(Base.g * 1.12f, 1.0f), std::min(Base.b * 1.12f, 1.0f), Alpha);
	const ColorRGBA Dark = ColorRGBA(Base.r * 0.72f, Base.g * 0.72f, Base.b * 0.72f, Alpha);
	const ColorRGBA Edge = ColorRGBA(Base.r * 0.85f, Base.g * 0.8f, Base.b * 0.75f, Alpha);
	const ColorRGBA Vein = ColorRGBA(Base.r * 0.5f, Base.g * 0.42f, Base.b * 0.35f, 0.75f * Alpha);

	constexpr int Segments = 5;
	const auto HalfWidth = [&](float t) { return 0.5f * W * std::pow(std::sin(pi * t), 0.75f) * (1.0f - 0.18f * t); };
	for(int i = 0; i < Segments; ++i)
	{
		const float t0 = i / (float)Segments, t1 = (i + 1) / (float)Segments;
		const float x0 = -L / 2.0f + L * t0, x1 = -L / 2.0f + L * t1;
		const float h0 = HalfWidth(t0), h1 = HalfWidth(t1);
		// the sunny half and the shady half
		DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(x0, -h0), vec2(x1, -h1), vec2(x0, 0.0f), vec2(x1, 0.0f), Edge, Edge, Light, Light);
		DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(x0, 0.0f), vec2(x1, 0.0f), vec2(x0, h0), vec2(x1, h1), Dark, Dark, Edge, Edge);
	}
	// stem and midrib
	const float Rib = std::max(0.6f, absolute(W) * 0.05f);
	DrawRect(Graphics(), P.m_Pos, P.m_Rot, -L * 0.62f, -Rib, L * 0.42f, Rib, Vein);
	// veins to both edges
	for(int k = 1; k <= 2; ++k)
	{
		const float x = -L / 2.0f + L * (0.12f + 0.26f * k);
		const float Reach = HalfWidth(0.3f + 0.24f * k) * 0.75f;
		const float Thin = Rib * 0.7f;
		DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(x, -Thin), vec2(x + L * 0.14f, -Reach - Thin), vec2(x, Thin), vec2(x + L * 0.14f, -Reach + Thin), Vein, Vein, Vein, Vein);
		DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(x, -Thin), vec2(x + L * 0.14f, Reach - Thin), vec2(x, Thin), vec2(x + L * 0.14f, Reach + Thin), Vein, Vein, Vein, Vein);
	}
}

// strokes of the letters of the label, in a box 0..1 (x) by 0..1 (y, top 0)
struct SStroke
{
	float m_X0, m_Y0, m_X1, m_Y1;
};
static void LetterStrokes(char Letter, std::vector<SStroke> &vOut)
{
	vOut.clear();
	const auto Poly = [&](std::initializer_list<vec2> Points) {
		const vec2 *pPrev = nullptr;
		for(const vec2 &Point : Points)
		{
			if(pPrev)
				vOut.push_back({pPrev->x, pPrev->y, Point.x, Point.y});
			pPrev = &Point;
		}
	};
	switch(Letter)
	{
	case 'A': Poly({{0.0f, 1.0f}, {0.5f, 0.0f}, {1.0f, 1.0f}}); Poly({{0.25f, 0.6f}, {0.75f, 0.6f}}); break;
	case 'B': Poly({{0.0f, 0.0f}, {0.0f, 1.0f}, {0.8f, 1.0f}, {1.0f, 0.85f}, {1.0f, 0.62f}, {0.8f, 0.5f}, {0.0f, 0.5f}}); Poly({{0.0f, 0.0f}, {0.72f, 0.0f}, {0.9f, 0.12f}, {0.9f, 0.38f}, {0.72f, 0.5f}}); break;
	case 'S': Poly({{1.0f, 0.1f}, {0.8f, 0.0f}, {0.2f, 0.0f}, {0.0f, 0.15f}, {0.0f, 0.38f}, {0.2f, 0.5f}, {0.8f, 0.5f}, {1.0f, 0.62f}, {1.0f, 0.85f}, {0.8f, 1.0f}, {0.2f, 1.0f}, {0.0f, 0.9f}}); break;
	case 'O': Poly({{0.25f, 0.0f}, {0.75f, 0.0f}, {1.0f, 0.25f}, {1.0f, 0.75f}, {0.75f, 1.0f}, {0.25f, 1.0f}, {0.0f, 0.75f}, {0.0f, 0.25f}, {0.25f, 0.0f}}); break;
	case 'L': Poly({{0.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}}); break;
	case 'U': Poly({{0.0f, 0.0f}, {0.0f, 0.78f}, {0.22f, 1.0f}, {0.78f, 1.0f}, {1.0f, 0.78f}, {1.0f, 0.0f}}); break;
	case 'T': Poly({{0.0f, 0.0f}, {1.0f, 0.0f}}); Poly({{0.5f, 0.0f}, {0.5f, 1.0f}}); break;
	case 'V': Poly({{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 0.0f}}); break;
	case 'D': Poly({{0.0f, 0.0f}, {0.0f, 1.0f}, {0.7f, 1.0f}, {1.0f, 0.72f}, {1.0f, 0.28f}, {0.7f, 0.0f}, {0.0f, 0.0f}}); break;
	case 'K': Poly({{0.0f, 0.0f}, {0.0f, 1.0f}}); Poly({{1.0f, 0.0f}, {0.0f, 0.58f}}); Poly({{0.32f, 0.4f}, {1.0f, 1.0f}}); break;
	}
}

// a word on the bottle, centered at (CenterX, Top) in bottle space, Height high
static void DrawWord(IGraphics *pGraphics, vec2 Pos, float Rot, const char *pWord, float CenterX, float Top, float Height, float Thickness, ColorRGBA Color)
{
	const float LetterW = Height * 0.62f;
	const float Gap = Height * 0.22f;
	const int Num = str_length(pWord);
	const float Width = Num * LetterW + (Num - 1) * Gap;
	float X = CenterX - Width / 2.0f;
	static std::vector<SStroke> s_avLetters[128];
	static bool s_LettersMade = false;
	if(!s_LettersMade)
	{
		s_LettersMade = true;
		for(const char Letter : {'A', 'B', 'S', 'O', 'L', 'U', 'T', 'V', 'D', 'K'})
			LetterStrokes(Letter, s_avLetters[(int)Letter]);
	}
	for(int i = 0; i < Num; ++i, X += LetterW + Gap)
	{
		for(const SStroke &Stroke : s_avLetters[(unsigned char)pWord[i] & 127])
		{
			const vec2 A(X + Stroke.m_X0 * LetterW, Top + Stroke.m_Y0 * Height);
			const vec2 B(X + Stroke.m_X1 * LetterW, Top + Stroke.m_Y1 * Height);
			const vec2 Dir = normalize(B - A);
			const vec2 Side = vec2(-Dir.y, Dir.x) * (Thickness * 0.5f);
			const vec2 Ext = Dir * (Thickness * 0.35f); // the ends overlap: no gaps at the corners
			DrawQuad(pGraphics, Pos, Rot, A - Ext - Side, B + Ext - Side, A - Ext + Side, B + Ext + Side, Color, Color, Color, Color);
		}
	}
}

void CFallingFx::RenderBottle(const SParticle &P, float Alpha)
{
	// an Absolut-like bottle along y (cap at -y): clear glass, round shoulders, a short neck, the name in blue
	const float H = P.m_Size;
	const float W = 0.42f * H;
	const float Neck = 0.075f * H;
	const ColorRGBA GlassL(0.88f, 0.95f, 1.0f, 0.5f * Alpha);
	const ColorRGBA GlassR(0.66f, 0.80f, 0.93f, 0.42f * Alpha);
	const ColorRGBA Blue(0.08f, 0.26f, 0.78f, 0.95f * Alpha);
	const ColorRGBA Cap(0.82f, 0.84f, 0.88f, Alpha);
	const ColorRGBA CapDark(0.48f, 0.5f, 0.56f, Alpha);
	const float ShoulderTop = -0.3f * H, BodyTop = -0.1f * H, Bottom = 0.5f * H;
	// body
	DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(-W / 2.0f, BodyTop), vec2(W / 2.0f, BodyTop), vec2(-W / 2.0f, Bottom), vec2(W / 2.0f, Bottom), GlassL, GlassR, GlassL, GlassR);
	// round shoulders
	constexpr int ShoulderSegments = 5;
	for(int i = 0; i < ShoulderSegments; ++i)
	{
		const float t0 = i / (float)ShoulderSegments * pi / 2.0f, t1 = (i + 1) / (float)ShoulderSegments * pi / 2.0f;
		const float x0 = Neck + (W / 2.0f - Neck) * std::cos(t0), x1 = Neck + (W / 2.0f - Neck) * std::cos(t1);
		const float y0 = BodyTop - (BodyTop - ShoulderTop) * std::sin(t0), y1 = BodyTop - (BodyTop - ShoulderTop) * std::sin(t1);
		DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(-x1, y1), vec2(x1, y1), vec2(-x0, y0), vec2(x0, y0), GlassL, GlassR, GlassL, GlassR);
	}
	// short neck, metal cap
	DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(-Neck, -0.4f * H), vec2(Neck, -0.4f * H), vec2(-Neck, ShoulderTop), vec2(Neck, ShoulderTop), GlassL, GlassR, GlassL, GlassR);
	DrawQuad(Graphics(), P.m_Pos, P.m_Rot, vec2(-Neck * 1.15f, -0.5f * H), vec2(Neck * 1.15f, -0.5f * H), vec2(-Neck * 1.15f, -0.4f * H), vec2(Neck * 1.15f, -0.4f * H), Cap, CapDark, Cap, CapDark);
	// the medallion: a blue ring at the shoulders
	constexpr int RingSegments = 10;
	const vec2 RingCenter(0.0f, -0.17f * H);
	const float RingR = 0.055f * H;
	for(int i = 0; i < RingSegments; ++i)
	{
		const float a0 = i / (float)RingSegments * 2.0f * pi, a1 = (i + 1) / (float)RingSegments * 2.0f * pi;
		const vec2 d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
		DrawQuad(Graphics(), P.m_Pos, P.m_Rot, RingCenter + d0 * RingR, RingCenter + d1 * RingR, RingCenter + d0 * (RingR * 0.6f), RingCenter + d1 * (RingR * 0.6f), Blue, Blue, Blue, Blue);
	}
	// the name and "VODKA" printed on the glass
	DrawWord(Graphics(), P.m_Pos, P.m_Rot, "ABSOLUT", 0.0f, 0.02f * H, 0.1f * H, std::max(0.8f, 0.022f * H), Blue);
	DrawWord(Graphics(), P.m_Pos, P.m_Rot, "VODKA", 0.0f, 0.17f * H, 0.065f * H, std::max(0.6f, 0.016f * H), Blue.WithAlpha(0.85f * Alpha));
	// a glint and the thick bottom
	DrawRect(Graphics(), P.m_Pos, P.m_Rot, -W / 2.0f + 0.035f * H, -0.08f * H, -W / 2.0f + 0.065f * H, 0.46f * H, ColorRGBA(1.0f, 1.0f, 1.0f, 0.35f * Alpha));
	DrawRect(Graphics(), P.m_Pos, P.m_Rot, -W / 2.0f, 0.465f * H, W / 2.0f, 0.5f * H, ColorRGBA(0.6f, 0.72f, 0.85f, 0.6f * Alpha));
}

void CFallingFx::OnRender()
{
	if(!g_Config.m_FcFx || (Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK))
	{
		m_vParticles.clear();
		m_HasLastView = false;
		return;
	}
	const float Delta = std::clamp(Client()->RenderFrameTime(), 0.0f, 0.05f);
	m_Time += Delta;

	// the picture of the game: the very screen the tees were drawn in this frame
	const CScreenRect PreviousScreen = Graphics()->GetScreen();
	const CScreenRect View = m_HasWorldScreen ? m_WorldScreen : PreviousScreen;
	Graphics()->MapScreen(View);
	const float Left = View.m_TopLeft.x, Top = View.m_TopLeft.y;
	const float ViewW = View.m_BottomRight.x - Left, ViewH = View.m_BottomRight.y - Top;

	// new ones above the picture (a bit wider, for the wind)
	const float Amount = g_Config.m_FcFxAmount / 100.0f * ViewW / 1400.0f;
	const int Type = g_Config.m_FcFxType;
	const float aRates[3] = {
		(Type == TYPE_SNOW || Type == TYPE_ALL) ? 40.0f * Amount : 0.0f,
		(Type == TYPE_LEAVES || Type == TYPE_ALL) ? 9.0f * Amount : 0.0f,
		(Type == TYPE_BOTTLES || Type == TYPE_ALL) ? 1.0f * Amount : 0.0f,
	};
	for(int Kind = 0; Kind < 3; ++Kind)
	{
		m_aSpawnCredit[Kind] += aRates[Kind] * Delta;
		while(m_aSpawnCredit[Kind] >= 1.0f)
		{
			m_aSpawnCredit[Kind] -= 1.0f;
			Spawn(Kind, Left - ViewW * 0.2f, Left + ViewW * 1.2f, Top - 80.0f, Top - 20.0f);
		}
	}
	// the camera moved (or just started): fill the new part of the picture like the falling would have
	const float SpawnWidth = ViewW * 1.4f;
	if(!m_HasLastView || absolute(Left - m_LastViewPos.x) > ViewW || absolute(Top - m_LastViewPos.y) > ViewH)
		FillArea(aRates, SpawnWidth, Left, Left + ViewW, Top, Top + ViewH);
	else
	{
		const float LastLeft = m_LastViewPos.x, LastTop = m_LastViewPos.y;
		if(Left > LastLeft)
			FillArea(aRates, SpawnWidth, LastLeft + ViewW, Left + ViewW, Top, Top + ViewH);
		else if(Left < LastLeft)
			FillArea(aRates, SpawnWidth, Left, LastLeft, Top, Top + ViewH);
		if(Top > LastTop)
			FillArea(aRates, SpawnWidth, Left, Left + ViewW, LastTop + ViewH, Top + ViewH);
		else if(Top < LastTop)
			FillArea(aRates, SpawnWidth, Left, Left + ViewW, Top, LastTop);
	}
	m_HasLastView = true;
	m_LastViewPos = vec2(Left, Top);

	Update(Delta, Top + ViewH, Top, ViewH);

	const float LieTime = (float)g_Config.m_FcFxLieTime;
	const auto FadeOf = [&](const SParticle &P) { return P.m_Lying ? SmoothStep((P.m_LyingTime - LieTime) / FADE_TIME) : 0.0f; };
	const auto Visible = [&](const SParticle &P) {
		return P.m_Pos.x > Left - P.m_Size && P.m_Pos.x < Left + ViewW + P.m_Size && P.m_Pos.y > Top - P.m_Size && P.m_Pos.y < Top + ViewH + P.m_Size;
	};

	// snow: the game's snowflake
	Graphics()->TextureSet(GameClient()->m_ExtrasSkin.m_SpriteParticleSnowflake);
	Graphics()->QuadsBegin();
	for(const SParticle &P : m_vParticles)
	{
		if(P.m_Kind != KIND_SNOW || !Visible(P) || (!P.m_Lying && P.m_Show < 0.02f))
			continue;
		const float Fade = FadeOf(P);
		const float Show = P.m_Lying ? 1.0f : P.m_Show;
		// lying it flattens; going away it melts: flatter, wider, see-through
		const float Land = P.m_Lying ? SettleOf(P.m_LyingTime / LAND_TIME) : 0.0f;
		const vec2 Scale = P.m_Lying ? vec2(mix(1.0f, 1.1f, Land) + 0.35f * Fade, mix(1.0f, 0.6f, Land) * (1.0f - 0.8f * Fade)) : vec2(1.0f, 1.0f);
		RenderSnow(P, (1.0f - Fade) * Show, Scale, Land);
	}
	Graphics()->QuadsEnd();
	Graphics()->QuadsSetRotation(0.0f);

	// leaves and bottles: shapes
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	for(SParticle &P : m_vParticles)
	{
		if(P.m_Kind == KIND_SNOW || !Visible(P) || (!P.m_Lying && P.m_Show < 0.02f))
			continue;
		const float Fade = FadeOf(P);
		const float Show = P.m_Lying ? 1.0f : P.m_Show;
		const float LandT = P.m_Lying ? std::clamp(P.m_LyingTime / LAND_TIME, 0.0f, 1.0f) : 1.0f;
		const float Land = SettleOf(LandT);
		if(P.m_Kind == KIND_LEAF)
		{
			// lands softly, going away it curls up, lifts a little and fades
			SParticle Shown = P;
			if(P.m_Lying)
			{
				Shown.m_Rot = mix(P.m_LandRot0, P.m_LandRot1, SmoothStep(LandT));
				Shown.m_Pos.y = mix(P.m_LandY0, P.m_Pos.y, Land);
			}
			Shown.m_Rot += Fade * 1.2f;
			Shown.m_Pos.y -= Fade * 6.0f;
			RenderLeaf(Shown, (1.0f - Fade) * Show, 1.0f - 0.5f * Fade);
		}
		else if(P.m_Kind == KIND_BOTTLE)
		{
			// it tips onto its side with a little hop, going away it sinks into the ground and fades
			SParticle Shown = P;
			if(P.m_Lying)
			{
				Shown.m_Rot = mix(P.m_LandRot0, P.m_LandRot1, SmoothStep(LandT));
				Shown.m_Pos.y = mix(P.m_LandY0, P.m_Pos.y, Land) - std::sin(LandT * pi) * (1.0f - LandT) * P.m_Size * 0.12f;
			}
			Shown.m_Pos.y += Fade * P.m_Size * 0.25f;
			RenderBottle(Shown, (1.0f - Fade) * Show);
		}
	}
	Graphics()->QuadsEnd();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	Graphics()->MapScreen(PreviousScreen);
}
