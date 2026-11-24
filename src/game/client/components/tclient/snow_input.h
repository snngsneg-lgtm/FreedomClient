/**
 * Snow fast input mode.
 * Ported from MeowClient Next (Author: hoshiro, Copyright (c) 2026).
 */
#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_SNOW_INPUT_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_SNOW_INPUT_H

#include <base/vmath.h>

#include <engine/client/enums.h>

#include <generated/protocol.h>

class CControls;
class CGameClient;

class CSnowInput
{
public:
	bool IsActive() const;
	float Amount() const;
	bool Others() const;
	CNetObj_PlayerInput &Input(int Dummy);
	const CNetObj_PlayerInput &Input(int Dummy) const;
	bool CheckNewInput(const CControls &Controls);
	void ResetActions();
	int PredictionTickOffset() const;
	// Hook logic is used while a local tee is involved in a hook interaction
	bool UseHookLogic(const CGameClient &GameClient) const;
	bool IsHookClient(const CGameClient &GameClient, int ClientId) const;
	bool IsHookLinkedClient(const CGameClient &GameClient, int ClientId) const;
	int HookAmountMs() const;
	int HookTickOffset() const;
	// Number of ticks predicted ahead for the local tee right now
	int SelfTickOffset(const CGameClient &GameClient) const;
	void ApplyOffset(float OffsetTicks, int &Tick, float &Intra) const;
	void ApplyHookOffset(int &Tick, float &Intra) const;
	bool TryGetPredPos(const CGameClient &GameClient, int ClientId, int Tick, float Intra, int MaxTick, vec2 &OutPos) const;
	// Applies the right offset for the client and samples the prediction history; returns false if nothing applies
	bool ApplyClientOffset(const CGameClient &GameClient, int ClientId, int &Tick, float &Intra) const;

private:
	CNetObj_PlayerInput m_aInput[NUM_DUMMIES] = {};
	bool m_HookAction = false;
	bool m_FireAction = false;
};

#endif
