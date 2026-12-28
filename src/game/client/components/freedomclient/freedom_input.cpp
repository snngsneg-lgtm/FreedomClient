#include "freedom_input.h"

#include <base/math.h>
#include <base/mem.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/shared/config.h>

#include <game/client/components/tclient/inputs.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>

// Times are in seconds, distances in pixels of the world (a tile is 32)
static constexpr float RELEASE_FADE = 0.008f; // back to where the tee stops: too short to look like a push
static constexpr float SLIDE_FADE = 0.080f; // let go in the air, or moving on before the slide was over
static constexpr float CORRECTION_FADE = 0.045f;
static constexpr float MAX_SLOW_CORRECTION = 12.0f; // the rest of a correction fades faster
static constexpr float MAX_CORRECTION = 64.0f; // more is a teleport or a respawn, not a wrong prediction

vec2 CFreedomInput::CFade::Get(int64_t Now, float Seconds) const
{
	if(Seconds <= 0.0f || (m_Value.x == 0.0f && m_Value.y == 0.0f))
		return vec2(0.0f, 0.0f);
	const float Age = std::max((Now - m_Time) / (float)time_freq(), 0.0f);
	return m_Value * std::exp(-Age / Seconds);
}

void CFreedomInput::CFade::Add(int64_t Now, float Seconds, vec2 Value)
{
	m_Value = Get(Now, Seconds) + Value;
	m_Time = Now;
}

static vec2 LimitLength(vec2 Value, float MaxLength)
{
	const float Length = length(Value);
	return Length > MaxLength ? Value * (MaxLength / Length) : Value;
}

void CFreedomInput::Reset()
{
	for(auto &Tee : m_aTees)
		ResetTee(Tee, -1);
	m_RegularTick = m_LastTick = m_PrevRegularTick = m_PrevLastTick = -1;
}

void CFreedomInput::ResetTee(CTee &Tee, int ClientId)
{
	Tee.m_ClientId = ClientId;
	Tee.m_Predicted = false;
	for(auto &State : Tee.m_aStates)
		State.m_Tick = -1;
	for(auto &Tick : Tee.m_aOldTicks)
		Tick = -1;
	Tee.m_InputChanged = Tee.m_DirectionReleased = false;
	Tee.m_AppliedTick = Tee.m_HookTick = Tee.m_AttackTick = -1;
	ClearFades(Tee);
}

void CFreedomInput::ClearFades(CTee &Tee)
{
	Tee.m_Correction = {};
	Tee.m_Release = {};
	Tee.m_Slide = Tee.m_ToRest = 0.0f;
}

bool CFreedomInput::IsActive() const
{
	return g_Config.m_TcFastInput && g_Config.m_TcFastInputMode == TC_INPUT_MODE_FREEDOM;
}

float CFreedomInput::Amount()
{
	return g_Config.m_FcFreedomInputTicks / 100.0f;
}

CFreedomInput::CTee *CFreedomInput::FindTee(int ClientId)
{
	for(auto &Tee : m_aTees)
		if(Tee.m_ClientId >= 0 && Tee.m_ClientId == ClientId)
			return &Tee;
	return nullptr;
}

const CFreedomInput::CTee *CFreedomInput::FindTee(int ClientId) const
{
	return const_cast<CFreedomInput *>(this)->FindTee(ClientId);
}

void CFreedomInput::OnInput(const CNetObj_PlayerInput *pBefore, const CNetObj_PlayerInput *pAfter)
{
	for(int Conn = 0; Conn < NUM_DUMMIES; ++Conn)
	{
		// with copied moves the dummy does what you do
		const int From = Conn != g_Config.m_ClDummy && g_Config.m_ClDummyCopyMoves ? g_Config.m_ClDummy : Conn;
		const CNetObj_PlayerInput &Before = pBefore[From];
		const CNetObj_PlayerInput &After = pAfter[From];
		if(mem_comp(&Before, &After, sizeof(Before)) == 0)
			continue;
		m_aTees[Conn].m_InputChanged = true;
		m_aTees[Conn].m_DirectionReleased = Before.m_Direction != 0 && After.m_Direction == 0;
	}
}

void CFreedomInput::StoreState(CTee &Tee, int Tick, CCharacter *pChar)
{
	CState &State = Tee.m_aStates[Tick % NUM_STATES];
	State.m_Tick = Tick;
	State.m_Pos = pChar->Core()->m_Pos;
	State.m_AttackTick = pChar->GetAttackTick();
	// the picture is never behind the last real tick
	if(Tick >= m_RegularTick - 1)
		State.m_Core = pChar->GetCore();
}

int CFreedomInput::BeginPrediction(CGameClient &GameClient, CCharacter *pLocalChar, CCharacter *pDummyChar)
{
	const int ExtraTicks = std::max((int)std::ceil(Amount()), 1);
	m_PrevRegularTick = m_RegularTick;
	m_PrevLastTick = m_LastTick;
	m_RegularTick = GameClient.Client()->PredGameTick(g_Config.m_ClDummy);
	m_LastTick = m_RegularTick + ExtraTicks;

	const int GameTick = GameClient.Client()->GameTick(g_Config.m_ClDummy);
	for(int Conn = 0; Conn < NUM_DUMMIES; ++Conn)
	{
		CTee &Tee = m_aTees[Conn];
		CCharacter *pChar = Conn == g_Config.m_ClDummy ? pLocalChar : pDummyChar;
		if(!pChar)
		{
			if(Tee.m_ClientId >= 0)
				ResetTee(Tee, -1);
			continue;
		}
		if(Tee.m_ClientId != pChar->GetCid())
			ResetTee(Tee, pChar->GetCid());

		for(int i = 0; i < NUM_STATES; ++i)
		{
			Tee.m_aOldTicks[i] = Tee.m_aStates[i].m_Tick;
			Tee.m_aOldPos[i] = Tee.m_aStates[i].m_Pos;
			Tee.m_aStates[i].m_Tick = -1;
		}
		Tee.m_Predicted = true;
		StoreState(Tee, GameTick, pChar);
	}
	return ExtraTicks;
}

void CFreedomInput::StoreTick(int Tick, CCharacter *pLocalChar, CCharacter *pDummyChar)
{
	for(int Conn = 0; Conn < NUM_DUMMIES; ++Conn)
	{
		CCharacter *pChar = Conn == g_Config.m_ClDummy ? pLocalChar : pDummyChar;
		if(pChar && m_aTees[Conn].m_ClientId == pChar->GetCid())
			StoreState(m_aTees[Conn], Tick, pChar);
	}
}

bool CFreedomInput::OldPos(const CTee &Tee, int Tick, vec2 &Pos)
{
	if(Tick < 0 || Tee.m_aOldTicks[Tick % NUM_STATES] != Tick)
		return false;
	Pos = Tee.m_aOldPos[Tick % NUM_STATES];
	return true;
}

bool CFreedomInput::NewPos(const CTee &Tee, int Tick, vec2 &Pos)
{
	if(Tick < 0 || Tee.m_aStates[Tick % NUM_STATES].m_Tick != Tick)
		return false;
	Pos = Tee.m_aStates[Tick % NUM_STATES].m_Pos;
	return true;
}

template<typename TPos>
bool CFreedomInput::Sample(const CTee &Tee, double Time, TPos &&PosAt, vec2 &Pos, vec2 *pVel)
{
	const int Tick = (int)std::ceil(Time);
	vec2 Prev, Cur;
	if(!PosAt(Tee, Tick - 1, Prev) || !PosAt(Tee, Tick, Cur))
		return false;
	Pos = mix(Prev, Cur, (float)(Time - (Tick - 1)));
	if(pVel)
		*pVel = Cur - Prev;
	return true;
}

double CFreedomInput::DisplayTime(const CGameClient &GameClient) const
{
	return (GameClient.Client()->PredGameTick(g_Config.m_ClDummy) - 1) + (double)GameClient.Client()->PredIntraGameTick(g_Config.m_ClDummy) + Amount();
}

void CFreedomInput::EndPrediction(CGameClient &GameClient)
{
	const int64_t Now = time_get();
	for(int Conn = 0; Conn < NUM_DUMMIES; ++Conn)
	{
		CTee &Tee = m_aTees[Conn];
		if(Tee.m_ClientId < 0 || !Tee.m_Predicted)
			continue;
		CompareTee(GameClient, Tee, Now);
		Tee.m_InputChanged = Tee.m_DirectionReleased = false;
		Tee.m_AppliedTick = -1;
	}
}

// The path of a tee was predicted again: what changed at the time that is on the screen, and why
void CFreedomInput::CompareTee(const CGameClient &GameClient, CTee &Tee, int64_t Now)
{
	const double Time = std::min({DisplayTime(GameClient), (double)m_PrevLastTick, (double)m_LastTick});
	vec2 Old, OldVel, New;
	if(m_PrevRegularTick < 0 || !Sample(Tee, Time, OldPos, Old, &OldVel) || !Sample(Tee, Time, NewPos, New))
	{
		ClearFades(Tee);
		return;
	}

	// Without a new key all of it is a correction. With one, the correction is what already changed on the
	// last tick that was real before; the rest is the answer to the key.
	const vec2 Change = New - Old;
	vec2 Correction = Change;
	if(Tee.m_InputChanged)
	{
		vec2 OldReal, NewReal;
		if(OldPos(Tee, m_PrevRegularTick, OldReal) && NewPos(Tee, m_PrevRegularTick, NewReal))
			Correction = NewReal - OldReal;
		else
			Correction = vec2(0.0f, 0.0f);
	}
	const vec2 Response = Change - Correction;

	if(length(Correction) > MAX_CORRECTION)
	{
		ClearFades(Tee);
		return;
	}

	// The answer to a key is shown at once, like in the other modes: catching up with it over a few frames
	// makes the tee visibly faster than it is. Only when a direction is let go the tee has to go back, it was
	// drawn too far ahead: a slow way back looks like something pushes it.
	if(Tee.m_DirectionReleased && Response.x * OldVel.x < 0.0f)
	{
		Tee.m_Slide -= Response.x;
		Tee.m_ToRest = 0.0f;
		Tee.m_SlideTime = Now;
		float ToRest;
		if(SlidesToRest(GameClient, Tee, Time, ToRest))
			StartSlide(Tee, ToRest, Now);
	}

	const vec2 Slow = LimitLength(Correction, MAX_SLOW_CORRECTION);
	Tee.m_Correction.Add(Now, CORRECTION_FADE, -Slow);
}

// A tee on the ground without a direction: how far it is from its place at Time (x) to where it will stand
bool CFreedomInput::SlidesToRest(const CGameClient &GameClient, const CTee &Tee, double Time, float &ToRest) const
{
	const int Tick = (int)std::ceil(Time);
	vec2 Pos;
	if(Tick < m_RegularTick - 1 || !Sample(Tee, Time, NewPos, Pos)) // there are no cores before that tick
		return false;
	const CState &State = Tee.m_aStates[Tick % NUM_STATES];
	const float Friction = State.m_Core.m_Tuning.m_GroundFriction;
	if(State.m_Core.m_Direction != 0 || Friction < 0.0f || Friction > 0.9f ||
		!GameClient.Collision()->IsOnGround(State.m_Pos, CCharacterCore::PhysicalSize()))
		return false;

	// the ticks to come, rounded like the core does it
	float X = State.m_Pos.x;
	float Vel = State.m_Core.m_Vel.x;
	for(int i = 0; i < 64 && absolute(Vel) > 0.1f; ++i)
	{
		Vel = round_to_int(Vel * Friction * 256.0f) / 256.0f;
		X = round_to_int(X + Vel);
	}
	ToRest = X - Pos.x;
	return true;
}

void CFreedomInput::StartSlide(CTee &Tee, float ToRest, int64_t Now)
{
	// drawn further than the tee will get: that part is taken back at once
	const float Kept = Tee.m_Slide > 0.0f ? std::clamp(ToRest, 0.0f, Tee.m_Slide) : std::clamp(ToRest, Tee.m_Slide, 0.0f);
	Tee.m_Release.Add(Now, RELEASE_FADE, vec2(Tee.m_Slide - Kept, 0.0f));
	Tee.m_Slide = Kept;
	Tee.m_ToRest = ToRest;
}

void CFreedomInput::UpdateSlide(const CGameClient &GameClient, CTee &Tee, double Time, int64_t Now) const
{
	const float Passed = std::max((Now - Tee.m_SlideTime) / (float)time_freq(), 0.0f);
	Tee.m_SlideTime = Now;
	if(absolute(Tee.m_Slide) < 0.05f)
	{
		Tee.m_Slide = Tee.m_ToRest = 0.0f;
		return;
	}
	float ToRest;
	if(!SlidesToRest(GameClient, Tee, Time, ToRest))
	{
		Tee.m_Slide *= std::exp(-Passed / SLIDE_FADE);
		Tee.m_ToRest = 0.0f;
	}
	else if(Tee.m_ToRest == 0.0f) // landed
		StartSlide(Tee, ToRest, Now);
	else
	{
		// the tee comes closer to its place, what is drawn ahead of it gets less by the same part
		Tee.m_Slide *= std::clamp(ToRest / Tee.m_ToRest, 0.0f, 1.0f);
		Tee.m_ToRest = ToRest;
	}
}

void CFreedomInput::UpdateFrame(CGameClient &GameClient)
{
	const double Time = std::min(DisplayTime(GameClient), (double)m_LastTick);
	const int64_t Now = time_get();
	for(auto &Tee : m_aTees)
	{
		Tee.m_HookTick = Tee.m_AttackTick = -1;
		if(Tee.m_ClientId < 0)
			continue;
		UpdateSlide(GameClient, Tee, Time, Now);

		// the state of the tee (weapon, hook, freeze...) at the time that is on the screen
		const int Tick = (int)std::ceil(Time);
		const CState &Cur = Tee.m_aStates[Tick % NUM_STATES];
		const CState &Prev = Tee.m_aStates[(Tick - 1) % NUM_STATES];
		if(Cur.m_Tick != Tick || Prev.m_Tick != Tick - 1 || Tick - 1 < m_RegularTick - 1)
			continue;
		if(Tee.m_AppliedTick != Tick)
		{
			GameClient.m_aClients[Tee.m_ClientId].m_Predicted = Cur.m_Core;
			GameClient.m_aClients[Tee.m_ClientId].m_PrevPredicted = Prev.m_Core;
			Tee.m_AppliedTick = Tick;
		}

		Tee.m_HookTick = Tee.m_AttackTick = Tick;
		Tee.m_HookPos = mix(Prev.m_Core.m_HookPos, Cur.m_Core.m_HookPos, (float)(Time - (Tick - 1)));
	}
}

vec2 CFreedomInput::VisualOffset(const CGameClient &GameClient, int ClientId, vec2 Pos) const
{
	const CTee *pTee = FindTee(ClientId);
	if(!pTee)
		return vec2(0.0f, 0.0f);
	const int64_t Now = time_get();
	const vec2 Offset = pTee->m_Correction.Get(Now, CORRECTION_FADE) + pTee->m_Release.Get(Now, RELEASE_FADE) + vec2(pTee->m_Slide, 0.0f);
	if(absolute(Offset.x) < 0.05f && absolute(Offset.y) < 0.05f)
		return vec2(0.0f, 0.0f);

	// not into a wall: up to it
	const CCollision *pCollision = GameClient.Collision();
	const vec2 Size = CCharacterCore::PhysicalSizeVec2();
	if(!pCollision->TestBox(Pos + Offset, Size) || pCollision->TestBox(Pos, Size))
		return Offset;
	vec2 Free = vec2(0.0f, 0.0f);
	for(int Axis = 0; Axis < 2; ++Axis)
	{
		const float Sign = Offset[Axis] < 0.0f ? -1.0f : 1.0f;
		const float Length = absolute(Offset[Axis]);
		float Done = 0.0f;
		while(Done < Length)
		{
			const float Next = std::min(Done + 1.0f, Length);
			vec2 Test = Free;
			Test[Axis] = Next * Sign;
			if(pCollision->TestBox(Pos + Test, Size))
				break;
			Done = Next;
		}
		Free[Axis] = Done * Sign;
	}
	return Free;
}

bool CFreedomInput::RenderPos(const CGameClient &GameClient, int ClientId, vec2 &Pos) const
{
	const double Now = DisplayTime(GameClient);
	if(m_LastTick < 0 || Now > m_LastTick + 1.0) // paused or not predicted anymore
		return false;

	const CTee *pTee = FindTee(ClientId);
	vec2 TeePos;
	if(!pTee || !Sample(*pTee, std::min(Now, (double)m_LastTick), NewPos, TeePos))
		return false;
	Pos = TeePos + VisualOffset(GameClient, ClientId, TeePos);
	return true;
}

void CFreedomInput::ApplyHook(int ClientId, CNetObj_Character &Prev, CNetObj_Character &Cur) const
{
	const CTee *pTee = FindTee(ClientId);
	if(!pTee || pTee->m_HookTick < 0)
		return;
	CNetObj_CharacterCore Core;
	pTee->m_aStates[pTee->m_HookTick % NUM_STATES].m_Core.Write(&Core);
	Cur.m_HookedPlayer = Core.m_HookedPlayer;
	Cur.m_HookState = Core.m_HookState;
	Cur.m_HookTick = Core.m_HookTick;
	Cur.m_HookDx = Core.m_HookDx;
	Cur.m_HookDy = Core.m_HookDy;
	Prev.m_HookX = Cur.m_HookX = round_to_int(pTee->m_HookPos.x);
	Prev.m_HookY = Cur.m_HookY = round_to_int(pTee->m_HookPos.y);
}

void CFreedomInput::ApplyAttack(int ClientId, CNetObj_Character &Cur) const
{
	const CTee *pTee = FindTee(ClientId);
	if(pTee && pTee->m_AttackTick >= 0)
		Cur.m_AttackTick = pTee->m_aStates[pTee->m_AttackTick % NUM_STATES].m_AttackTick;
}

float CFreedomInput::AttackAhead(int ClientId) const
{
	if(!IsActive())
		return 0.0f;
	const CTee *pTee = FindTee(ClientId);
	return pTee && pTee->m_AttackTick >= 0 ? Amount() : 0.0f;
}
