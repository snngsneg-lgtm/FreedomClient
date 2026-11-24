/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_CLOUD_INPUT_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_CLOUD_INPUT_H

#include <base/vmath.h>

#include <engine/client/enums.h>

#include <generated/protocol.h>

class CControls;
class CGameClient;

// Per-tick fast input that keeps its own input copy and samples the prediction
// history at an exact tick offset. Handles two modes:
//  - Cloud (TC_INPUT_MODE_CLOUD)
//  - Meow  (TC_INPUT_MODE_MEOW, logic from MeowClient by hoshiro)
class CCloudInput
{
public:
	void Reset();
	bool IsActive() const;
	int Mode() const;
	bool IsMeowMode() const;
	float Amount() const;
	// Whether the prediction is also applied to other tees right now
	bool OthersEnabled(const CGameClient &GameClient) const;
	int SelfTickOffset() const;
	int OthersTickOffset() const;
	CNetObj_PlayerInput &Input(int Dummy);
	const CNetObj_PlayerInput &Input(int Dummy) const;
	bool CheckNewInput(const CControls &Controls);
	void ApplyOffset(const CGameClient &GameClient, int ClientId, int &Tick, float &Intra) const;
	bool TryGetPredPos(const CGameClient &GameClient, int ClientId, int Tick, float Intra, vec2 &OutPos) const;

private:
	bool OthersConfig() const;
	CNetObj_PlayerInput m_aInput[NUM_DUMMIES] = {};
};

#endif
