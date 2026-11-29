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

	// Freedom: lock at the race start and before a kill, kill hold (/kill)
	bool m_aTeamLocked[NUM_DUMMIES] = {}; // locked by us or by the server message "locked your team"
	int m_aLastRaceTick[NUM_DUMMIES] = {-1, -1};
	int m_LastDummy = 0;
	int64_t m_PendingKillTime = 0;
	bool m_KillBypass = false;
	int m_KillHoldKey = -1;
	int64_t m_KillHoldStart = 0;
	bool m_KillHoldSent = false;
	bool LockableTeam(int Dummy, int *pTeam = nullptr) const;
	void SendLock(int Dummy);
	void UpdateKill();

public:
	int Sizeof() const override { return sizeof(*this); }

	void OnReset() override;
	void OnUpdate() override;
	void OnMessage(int MsgType, void *pRawMsg) override;

	// Freedom: called from CGameClient::SendKill, true when the kill waits for the team lock
	bool InterceptKill();
	// Freedom: the kill command ran, Key is the key of its bind (-1 when not from a key)
	void OnKillCommand(int Key);

	// Called from CControls
	void UpdateGoresMode();
	void OnGoresFireInput(int Pressed);
};

#endif
