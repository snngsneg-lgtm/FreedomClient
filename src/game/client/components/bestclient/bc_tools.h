/* Copyright © 2026 BestProject Team */
// Gores mode and automatic team lock, extracted from BestClient's CBestClient (MIT license).
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_BC_TOOLS_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_BC_TOOLS_H

#include <engine/client/enums.h>

#include <game/client/component.h>
#include <game/teamscore.h>

#include <cstdint>

class CBcTools : public CComponent
{
	bool m_GoresHeavyWeapon = false;

	int m_aAutoTeamLockLastTeam[NUM_DUMMIES] = {TEAM_FLOCK, TEAM_FLOCK};
	int64_t m_aAutoTeamLockDeadlineTick[NUM_DUMMIES] = {};
	bool m_aAutoTeamLockPending[NUM_DUMMIES] = {};

	void UpdateAutoTeamLock();

public:
	int Sizeof() const override { return sizeof(*this); }

	void OnReset() override;
	void OnUpdate() override;

	// Called from CControls
	void UpdateGoresMode();
	void OnGoresFireInput(int Pressed);
};

#endif
