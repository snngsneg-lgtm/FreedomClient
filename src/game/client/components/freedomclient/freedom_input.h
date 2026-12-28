#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FREEDOM_INPUT_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FREEDOM_INPUT_H

#include <base/vmath.h>

#include <engine/client/enums.h>

#include <generated/protocol.h>

#include <game/gamecore.h>

#include <cstdint>

class CCharacter;
class CGameClient;

// Freedom: the "Freedom" input mode (tc_fast_input_mode 12).
//
// Like the other fast input modes it only changes the picture: a few ticks after the last real one are
// simulated with the keys that are held right now, and your tee is drawn there. The server gets exactly the
// same input as without it. The other modes draw the tee at a fixed offset. This one:
// - stops where the tee is going to stand when a direction is let go; the other modes throw it back in one
//   frame, further than that, and then let it slide forward again;
// - fades out the difference when the path changes without a key (the server disagreed, somebody ran into
//   you).
// The other tees (fc_freedom_input_others) are drawn as far ahead as yours, like in the other modes.
class CFreedomInput
{
public:
	void Reset();
	bool IsActive() const;

	// The look-ahead in ticks
	static float Amount();

	// After the keys were read and changed: the input that is predicted with (of both connections) before
	// and after
	void OnInput(const CNetObj_PlayerInput *pBefore, const CNetObj_PlayerInput *pAfter);
	// Around the loop of CGameClient::OnPredict, returns how many ticks to simulate after the last real one
	int BeginPrediction(CGameClient &GameClient, CCharacter *pLocalChar, CCharacter *pDummyChar);
	void StoreTick(int Tick, CCharacter *pLocalChar, CCharacter *pDummyChar);
	void EndPrediction(CGameClient &GameClient);

	// Once per frame, before the characters are placed
	void UpdateFrame(CGameClient &GameClient);
	// The position to draw a tee at, false: not predicted by this mode
	bool RenderPos(const CGameClient &GameClient, int ClientId, vec2 &Pos) const;
	// The part of the changes of the path that is not shown yet
	vec2 VisualOffset(const CGameClient &GameClient, int ClientId, vec2 Pos) const;
	// The hook and the last attack of a local tee are drawn at the same time as the tee
	void ApplyHook(int ClientId, CNetObj_Character &Prev, CNetObj_Character &Cur) const;
	void ApplyAttack(int ClientId, CNetObj_Character &Cur) const;
	// How far ahead the attack is drawn in ticks, 0: not by this mode
	float AttackAhead(int ClientId) const;

private:
	static constexpr int NUM_STATES = 16;

	// A simulated tick of a local tee
	struct CState
	{
		int m_Tick = -1;
		int m_AttackTick = 0;
		vec2 m_Pos = vec2(0.0f, 0.0f);
		CCharacterCore m_Core;
	};

	// A difference to the real path that goes away
	struct CFade
	{
		vec2 m_Value = vec2(0.0f, 0.0f);
		int64_t m_Time = 0;

		vec2 Get(int64_t Now, float Seconds) const;
		void Add(int64_t Now, float Seconds, vec2 Value);
	};

	struct CTee
	{
		int m_ClientId = -1;
		bool m_Predicted = false; // simulated in the last prediction
		CState m_aStates[NUM_STATES];

		// the path of the prediction before the last one
		int m_aOldTicks[NUM_STATES];
		vec2 m_aOldPos[NUM_STATES];

		bool m_InputChanged = false;
		bool m_DirectionReleased = false;

		CFade m_Correction;
		// A direction was let go and the tee was drawn too far ahead: the part that is taken back at once...
		CFade m_Release;
		// ...and the part (x) that the tee slides by itself, until then it is drawn at the end of its slide
		float m_Slide = 0.0f;
		float m_ToRest = 0.0f; // from the path to that end in the last frame, 0: not sliding
		int64_t m_SlideTime = 0;

		// this frame
		int m_AppliedTick = -1;
		int m_HookTick = -1;
		int m_AttackTick = -1;
		vec2 m_HookPos = vec2(0.0f, 0.0f);
	};

	CTee m_aTees[NUM_DUMMIES];

	int m_RegularTick = -1; // the last real tick of the last prediction
	int m_LastTick = -1; // and the last simulated one
	int m_PrevRegularTick = -1; // the same of the prediction before
	int m_PrevLastTick = -1;

	CTee *FindTee(int ClientId);
	const CTee *FindTee(int ClientId) const;
	void ResetTee(CTee &Tee, int ClientId);
	static void ClearFades(CTee &Tee);
	void StoreState(CTee &Tee, int Tick, CCharacter *pChar);
	void CompareTee(const CGameClient &GameClient, CTee &Tee, int64_t Now);
	bool SlidesToRest(const CGameClient &GameClient, const CTee &Tee, double Time, float &ToRest) const;
	static void StartSlide(CTee &Tee, float ToRest, int64_t Now);
	void UpdateSlide(const CGameClient &GameClient, CTee &Tee, double Time, int64_t Now) const;

	double DisplayTime(const CGameClient &GameClient) const;
	static bool OldPos(const CTee &Tee, int Tick, vec2 &Pos);
	static bool NewPos(const CTee &Tee, int Tick, vec2 &Pos);
	template<typename TPos>
	static bool Sample(const CTee &Tee, double Time, TPos &&PosAt, vec2 &Pos, vec2 *pVel = nullptr);
};

#endif
