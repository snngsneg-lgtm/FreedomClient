/* Copyright © 2026 BestProject Team */
// Gores mode and automatic team lock, extracted from BestClient's CBestClient (MIT license).
#include "bc_tools.h"

#include <base/time.h>

#include <engine/shared/config.h>

#include <generated/protocol.h>

#include <algorithm>

#include <game/client/gameclient.h>

void CBcTools::OnReset()
{
	m_GoresHeavyWeapon = false;
	for(int Dummy = 0; Dummy < NUM_DUMMIES; ++Dummy)
	{
		m_aAutoTeamLockLastTeam[Dummy] = TEAM_FLOCK;
		m_aAutoTeamLockDeadlineTick[Dummy] = 0;
		m_aAutoTeamLockPending[Dummy] = false;
		m_aTeamLocked[Dummy] = false;
		m_aLastRaceTick[Dummy] = -1;
	}
	m_PendingKillTime = 0;
	m_KillHoldKey = -1;
}

void CBcTools::OnUpdate()
{
	UpdateAutoTeamLock();
	UpdateKill();
}

// Freedom: the server tells the team when it gets locked or unlocked (main connection)
void CBcTools::OnMessage(int MsgType, void *pRawMsg)
{
	if(MsgType != NETMSGTYPE_SV_CHAT)
		return;
	const CNetMsg_Sv_Chat *pMsg = static_cast<const CNetMsg_Sv_Chat *>(pRawMsg);
	if(pMsg->m_ClientId >= 0 || pMsg->m_pMessage == nullptr)
		return;
	if(str_find(pMsg->m_pMessage, "' unlocked your team."))
		m_aTeamLocked[0] = false;
	else if(str_find(pMsg->m_pMessage, "' locked your team."))
		m_aTeamLocked[0] = true;
}

bool CBcTools::LockableTeam(int Dummy, int *pTeam) const
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return false;
	const int ClientId = GameClient()->m_aLocalIds[Dummy];
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return false;
	const int Team = GameClient()->m_Teams.Team(ClientId);
	if(pTeam)
		*pTeam = Team;
	return Team > TEAM_FLOCK && Team < TEAM_SUPER;
}

void CBcTools::SendLock(int Dummy)
{
	if(m_aTeamLocked[Dummy] || !LockableTeam(Dummy))
		return;
	GameClient()->m_Chat.SendChat(0, "/lock 1");
	m_aTeamLocked[Dummy] = true;
}

bool CBcTools::InterceptKill()
{
	if(m_KillBypass || !g_Config.m_FcAutoLockKill)
		return false;
	if(m_PendingKillTime != 0)
		return true; // already waiting for the lock
	const int Dummy = g_Config.m_ClDummy;
	if(m_aTeamLocked[Dummy] || !LockableTeam(Dummy))
		return false;
	SendLock(Dummy);
	// the kill goes once the lock is surely on the server: a round trip and a bit
	int LatencyMs = 100;
	const int ClientId = GameClient()->m_aLocalIds[Dummy];
	if(ClientId >= 0 && ClientId < MAX_CLIENTS && GameClient()->m_Snap.m_apPlayerInfos[ClientId])
		LatencyMs = GameClient()->m_Snap.m_apPlayerInfos[ClientId]->m_Latency;
	const int DelayMs = std::clamp(LatencyMs * 2 + 150, 200, 1000);
	m_PendingKillTime = time_get() + time_freq() * DelayMs / 1000;
	return true;
}

void CBcTools::OnKillCommand(int Key)
{
	if(Key <= 0 || !g_Config.m_FcKillHold)
		return;
	if(Key == m_KillHoldKey && Input()->KeyIsPressed(Key))
		return; // the same press, repeated
	m_KillHoldKey = Key;
	m_KillHoldStart = time_get();
	m_KillHoldSent = false;
}

void CBcTools::UpdateKill()
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		m_PendingKillTime = 0;
		m_KillHoldKey = -1;
		return;
	}
	if(m_PendingKillTime != 0 && time_get() >= m_PendingKillTime)
	{
		m_PendingKillTime = 0;
		m_KillBypass = true;
		GameClient()->SendKill();
		m_KillBypass = false;
	}
	if(m_KillHoldKey > 0)
	{
		if(!g_Config.m_FcKillHold || !Input()->KeyIsPressed(m_KillHoldKey))
			m_KillHoldKey = -1;
		else if(!m_KillHoldSent && time_get() - m_KillHoldStart >= time_freq() * g_Config.m_FcKillHoldTime)
		{
			GameClient()->m_Chat.SendChat(0, "/kill");
			m_KillHoldSent = true;
		}
	}
}

void CBcTools::UpdateGoresMode()
{
	if(!g_Config.m_BcGoresMode || !GameClient()->m_Snap.m_pLocalCharacter)
	{
		m_GoresHeavyWeapon = false;
		return;
	}

	const int CurWeapon = GameClient()->m_Snap.m_pLocalCharacter->m_Weapon;
	m_GoresHeavyWeapon = CurWeapon == WEAPON_GRENADE || CurWeapon == WEAPON_LASER || CurWeapon == WEAPON_SHOTGUN;
	if(g_Config.m_BcGoresModeDisableIfWeapons && m_GoresHeavyWeapon)
		return;

	// Holding the hammer outside of a hit: switch back to the gun
	if(CurWeapon == WEAPON_HAMMER)
		GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = WEAPON_GUN + 1;
}

void CBcTools::OnGoresFireInput(int Pressed)
{
	if(!g_Config.m_BcGoresMode)
		return;
	if(g_Config.m_BcGoresModeDisableIfWeapons && m_GoresHeavyWeapon)
		return;

	// Fire swaps to the previous weapon (hammer), entity-like gores controls
	int *pPrevWeapon = &GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_PrevWeapon;
	if(((*pPrevWeapon) & 1) != Pressed)
		(*pPrevWeapon)++;
	*pPrevWeapon &= INPUT_STATE_MASK;
	GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = 0;
}

void CBcTools::UpdateAutoTeamLock()
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		for(int Dummy = 0; Dummy < NUM_DUMMIES; ++Dummy)
		{
			m_aAutoTeamLockLastTeam[Dummy] = TEAM_FLOCK;
			m_aAutoTeamLockDeadlineTick[Dummy] = 0;
			m_aAutoTeamLockPending[Dummy] = false;
		}
		return;
	}

	const int Dummy = g_Config.m_ClDummy;
	const int ClientId = GameClient()->m_aLocalIds[Dummy];
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
	{
		m_aAutoTeamLockLastTeam[Dummy] = TEAM_FLOCK;
		m_aAutoTeamLockDeadlineTick[Dummy] = 0;
		m_aAutoTeamLockPending[Dummy] = false;
		return;
	}

	const int Team = GameClient()->m_Teams.Team(ClientId);
	const bool TeamCanBeLocked = Team > TEAM_FLOCK && Team < TEAM_SUPER;
	const bool LastTeamCanBeLocked = m_aAutoTeamLockLastTeam[Dummy] > TEAM_FLOCK && m_aAutoTeamLockLastTeam[Dummy] < TEAM_SUPER;

	// Freedom: a new team is not locked by us (a locked one can't be joined, so it is unlocked)
	if(Team != m_aAutoTeamLockLastTeam[Dummy])
		m_aTeamLocked[Dummy] = false;

	// Freedom: lock when the race starts
	const int RaceTick = GameClient()->LastRaceTick();
	if(Dummy == m_LastDummy && g_Config.m_FcAutoLockStart && RaceTick >= 0 && RaceTick != m_aLastRaceTick[Dummy] && TeamCanBeLocked && !GameClient()->m_Snap.m_SpecInfo.m_Active)
		SendLock(Dummy);
	m_aLastRaceTick[Dummy] = RaceTick;
	m_LastDummy = Dummy;

	if(!g_Config.m_BcAutoTeamLock)
	{
		m_aAutoTeamLockLastTeam[Dummy] = Team;
		m_aAutoTeamLockDeadlineTick[Dummy] = 0;
		m_aAutoTeamLockPending[Dummy] = false;
		return;
	}

	// Joined a new team: lock it after the configured delay
	if(TeamCanBeLocked && (!LastTeamCanBeLocked || Team != m_aAutoTeamLockLastTeam[Dummy]))
	{
		const int DelayTicks = g_Config.m_BcAutoTeamLockDelay * Client()->GameTickSpeed();
		m_aAutoTeamLockDeadlineTick[Dummy] = (int64_t)Client()->GameTick(Dummy) + DelayTicks;
		m_aAutoTeamLockPending[Dummy] = true;
	}
	else if(!TeamCanBeLocked)
	{
		m_aAutoTeamLockDeadlineTick[Dummy] = 0;
		m_aAutoTeamLockPending[Dummy] = false;
	}

	if(m_aAutoTeamLockPending[Dummy] && TeamCanBeLocked && Client()->GameTick(Dummy) >= m_aAutoTeamLockDeadlineTick[Dummy])
	{
		SendLock(Dummy);
		m_aAutoTeamLockPending[Dummy] = false;
	}

	m_aAutoTeamLockLastTeam[Dummy] = Team;
}
