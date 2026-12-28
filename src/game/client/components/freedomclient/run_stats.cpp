#include "run_stats.h"

#include <base/io.h>
#include <base/str.h>

#include <engine/graphics.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <generated/protocol.h>

#include <game/client/components/hud_layout.h>
#include <game/client/gameclient.h>
#include <game/collision.h>
#include <game/mapitems.h>
#include <game/teamscore.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>

static constexpr const char *RUNS_FILE = "freedom_runs.txt";
static constexpr int MIN_RUN_MS = 2000; // shorter runs (a reset right at the start) are not kept

// ---- titles -------------------------------------------------------------------------------------

static const int gs_aTitleScores[CRunStats::NUM_TITLES] = {0, 50, 250, 1000, 2500, 5000, 10000};

int CRunStats::TitleForScore(int Score)
{
	int Title = 0;
	for(int i = 0; i < NUM_TITLES; ++i)
		if(Score >= gs_aTitleScores[i])
			Title = i;
	return Title;
}

const char *CRunStats::TitleName(int Title, bool Russian)
{
	static const char *const s_apRu[NUM_TITLES] = {"Нуб", "Новичок", "Игрок", "Опытный", "Про", "Мастер", "Хакер"};
	static const char *const s_apEn[NUM_TITLES] = {"Noob", "Rookie", "Player", "Skilled", "Pro", "Master", "Hacker"};
	Title = std::clamp(Title, 0, (int)NUM_TITLES - 1);
	return Russian ? s_apRu[Title] : s_apEn[Title];
}

ColorRGBA CRunStats::TitleColor(int Title)
{
	static const ColorRGBA s_aColors[NUM_TITLES] = {
		ColorRGBA(0.75f, 0.75f, 0.75f, 1.0f),
		ColorRGBA(0.70f, 0.95f, 0.70f, 1.0f),
		ColorRGBA(0.40f, 0.90f, 0.45f, 1.0f),
		ColorRGBA(0.40f, 0.75f, 1.00f, 1.0f),
		ColorRGBA(0.75f, 0.50f, 1.00f, 1.0f),
		ColorRGBA(1.00f, 0.65f, 0.20f, 1.0f),
		ColorRGBA(1.00f, 0.25f, 0.25f, 1.0f),
	};
	return s_aColors[std::clamp(Title, 0, (int)NUM_TITLES - 1)];
}

int CRunStats::OwnTitle() const
{
	const int Score = g_Config.m_FcStatsSaves + 3 * g_Config.m_FcStatsAleds + g_Config.m_FcStatsRuns / 5;
	return TitleForScore(Score);
}

// ---- tracking -----------------------------------------------------------------------------------

void CRunStats::ResetTracking()
{
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		m_aPlayerIndex[i] = -1;
		m_aTrack[i] = STrack();
		m_aLastAttackTick[i] = -1;
		m_aHammerAttackTick[i] = -1000;
		m_aKillTick[i] = -1000;
	}
}

void CRunStats::OnInit()
{
	ResetTracking();
	LoadHistory();
}

void CRunStats::OnReset()
{
	if(m_Running)
		EndRun(false);
	for(int Conn = 0; Conn < NUM_DUMMIES; ++Conn)
		CommitHeldRun(Conn);
	m_Running = false;
	m_OnGores = false;
	m_LastRaceTick = -1;
	m_Conn = g_Config.m_ClDummy;
	m_Team = 0;
	m_Current = SRun();
	ResetTracking();
}

void CRunStats::OnStateChange(int NewState, int OldState)
{
	if(OldState == IClient::STATE_ONLINE && NewState != IClient::STATE_ONLINE)
		OnReset();
}

CRunStats::SPlayer *CRunStats::Player(int ClientId)
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return nullptr;
	if(m_aPlayerIndex[ClientId] < 0)
	{
		const char *pName = GameClient()->m_aClients[ClientId].m_aName;
		// the same name again (left and came back): the same row
		for(size_t i = 0; i < m_Current.m_vPlayers.size(); ++i)
			if(m_Current.m_vPlayers[i].m_Name == pName)
				m_aPlayerIndex[ClientId] = (int)i;
		if(m_aPlayerIndex[ClientId] < 0)
		{
			SPlayer NewPlayer;
			NewPlayer.m_Name = pName;
			m_Current.m_vPlayers.push_back(NewPlayer);
			m_aPlayerIndex[ClientId] = (int)m_Current.m_vPlayers.size() - 1;
		}
	}
	return &m_Current.m_vPlayers[m_aPlayerIndex[ClientId]];
}

void CRunStats::StartRun(int Tick)
{
	m_Current = SRun();
	m_Current.m_StartTime = (int64_t)std::time(nullptr);
	m_Current.m_Map = GameClient()->Map()->BaseName();
	for(int &Index : m_aPlayerIndex)
		Index = -1;
	m_RunStartTick = Tick;
	m_Running = true;
	m_RunSerial++;
}

// the save (and the aled) for the saver and the fall he was saved from; Sign -1 takes them back
void CRunStats::CreditSave(STrack &Track, int Target, int Sign)
{
	if(Sign < 0 && (!Track.m_Credited || !m_Running || Track.m_CreditRun != m_RunSerial))
	{
		Track.m_Credited = false;
		return;
	}
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	const bool Solo = m_Team == TEAM_FLOCK;
	const auto Credit = [&](int ClientId) -> SPlayer * { return m_Running && (!Solo || ClientId == LocalId) ? Player(ClientId) : nullptr; };
	if(SPlayer *pSaver = Credit(Track.m_Saver))
	{
		pSaver->m_Saves = std::max(0, pSaver->m_Saves + Sign);
		if(Track.m_Aled)
			pSaver->m_Aleds = std::max(0, pSaver->m_Aleds + Sign);
	}
	if(Sign > 0)
	{
		Track.m_CreditedFall = !Track.m_FallCounted;
		Track.m_FallCounted = true;
	}
	if(Track.m_CreditedFall)
	{
		if(SPlayer *pPlayer = Credit(Target))
			pPlayer->m_Freezes = std::max(0, pPlayer->m_Freezes + Sign);
		if(Sign < 0)
			Track.m_FallCounted = false;
	}
	Track.m_Credited = Sign > 0;
	Track.m_CreditRun = m_RunSerial;
}

int CRunStats::RunDurationMs() const
{
	return (int)((int64_t)(m_LastTick - m_RunStartTick) * 1000 / std::max(1, Client()->GameTickSpeed()));
}

void CRunStats::EndRun(bool Finished)
{
	if(!m_Running)
		return;
	m_Running = false;
	m_Current.m_Finished = Finished;
	m_Current.m_DurationMs = RunDurationMs();
	CommitRun(m_Current, m_OwnName);
}

// switched to the other connection: keep the run, it is not over
void CRunStats::HoldRun()
{
	if(!m_Running)
		return;
	m_Running = false;
	m_Current.m_DurationMs = RunDurationMs();
	CommitHeldRun(m_Conn);
	SHeldRun &Held = m_aHeldRuns[m_Conn];
	Held.m_Valid = true;
	Held.m_Run = m_Current;
	Held.m_OwnName = m_OwnName;
	Held.m_StartTick = m_RunStartTick;
	Held.m_Team = m_Team;
}

void CRunStats::CommitHeldRun(int Conn)
{
	if(m_aHeldRuns[Conn].m_Valid)
		CommitRun(m_aHeldRuns[Conn].m_Run, m_aHeldRuns[Conn].m_OwnName);
	m_aHeldRuns[Conn] = SHeldRun();
}

// a run is over: your totals (titles) and the history
void CRunStats::CommitRun(const SRun &Run, const std::string &OwnName)
{
	if(Run.m_DurationMs < MIN_RUN_MS && !Run.m_Finished)
		return;

	for(const SPlayer &Player : Run.m_vPlayers)
	{
		if(Player.m_Name != OwnName)
			continue;
		g_Config.m_FcStatsSaves = std::min(g_Config.m_FcStatsSaves + Player.m_Saves, 2000000000);
		g_Config.m_FcStatsAleds = std::min(g_Config.m_FcStatsAleds + Player.m_Aleds, 2000000000);
		g_Config.m_FcStatsFreezes = std::min(g_Config.m_FcStatsFreezes + Player.m_Freezes, 2000000000);
	}
	g_Config.m_FcStatsRuns = std::min(g_Config.m_FcStatsRuns + 1, 2000000000);

	m_vHistory.push_back(Run);
	AppendHistory(Run);
}

void CRunStats::OnMessage(int MsgType, void *pRawMsg)
{
	const int KillTick = Client()->GameTick(g_Config.m_ClDummy);
	if(MsgType == NETMSGTYPE_SV_KILLMSG)
	{
		const int Victim = ((const CNetMsg_Sv_KillMsg *)pRawMsg)->m_Victim;
		if(Victim >= 0 && Victim < MAX_CLIENTS)
			m_aKillTick[Victim] = KillTick;
	}
	else if(MsgType == NETMSGTYPE_SV_KILLMSGTEAM)
	{
		const int KilledTeam = ((const CNetMsg_Sv_KillMsgTeam *)pRawMsg)->m_Team;
		for(int i = 0; i < MAX_CLIENTS; ++i)
			if(GameClient()->m_Teams.Team(i) == KilledTeam)
				m_aKillTick[i] = KillTick;
	}
	if(MsgType != NETMSGTYPE_SV_RACEFINISH || !m_Running)
		return;
	const CNetMsg_Sv_RaceFinish *pMsg = (const CNetMsg_Sv_RaceFinish *)pRawMsg;
	if(pMsg->m_ClientId == GameClient()->m_Snap.m_LocalClientId)
		EndRun(true);
}

// by the game type (Gores, E-Gores, ...) or the name of the server (some have a game type of their own)
bool CRunStats::IsGoresServer() const
{
	const auto IsGores = [](const CServerInfo &Info) {
		for(const char *pText : {Info.m_aGameType, Info.m_aName})
			for(const char *pWord : {"gores", "горес", "ГОРЕС", "Горес"})
				if(str_find_nocase(pText, pWord))
					return true;
		return false;
	};
	if(IsGores(Client()->ServerInfo()) || str_find_nocase(GameClient()->m_GameInfo.m_aGameType, "gores"))
		return true;
	// the info of the server itself can come later
	if(GameClient()->m_ConnectServerInfo.has_value() && IsGores(*GameClient()->m_ConnectServerInfo))
		return true;
	const IServerBrowser::CServerEntry *pEntry = ServerBrowser()->Find(Client()->ServerAddress());
	return pEntry && IsGores(pEntry->m_Info);
}

void CRunStats::OnNewSnapshot()
{
	if(!g_Config.m_FcRunStats || Client()->State() != IClient::STATE_ONLINE)
		return;
	m_OnGores = m_OnGores || IsGoresServer();
	if(!m_OnGores)
		return;
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return;

	const int Tick = Client()->GameTick(g_Config.m_ClDummy);
	const int Team = GameClient()->m_Teams.Team(LocalId);
	// team 0: only you are counted (the others there are not your team)
	const bool Solo = Team == TEAM_FLOCK;
	const bool InTeam = Team >= TEAM_FLOCK && Team < TEAM_SUPER;
	const auto &Snap = GameClient()->m_Snap;
	const bool Spectating = Snap.m_SpecInfo.m_Active;
	// from this snapshot: LastRaceTick() is updated only after the components, so right after switching to the
	// dummy it still has the race of the other one
	const bool RaceKnown = !Spectating && Snap.m_pGameInfoObj && Snap.m_pLocalCharacter;
	const int RaceTick = RaceKnown && (Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_RACETIME) && GameClient()->m_GameInfo.m_Race ? -Snap.m_pGameInfoObj->m_WarmupTimer : -1;

	// switched between you and the dummy: in the same team it is the same run, else the run waits for you
	const int Conn = g_Config.m_ClDummy;
	if(Conn != m_Conn)
	{
		if(!m_Running || Team != m_Team || Solo || (RaceKnown && RaceTick != m_LastRaceTick))
		{
			HoldRun();
			m_LastRaceTick = -2; // look at the race of this one anew
			m_Team = Team;
		}
		m_Conn = Conn;
	}
	m_LastTick = Tick;
	m_OwnName = GameClient()->m_aClients[LocalId].m_aName;

	if(Team != m_Team && m_Running)
		EndRun(false); // left the team
	m_Team = Team;

	// runs: crossing the start line starts one, a reset (no race time) or a new start ends it
	if(Spectating)
	{
		// only looking around (/spec, /pause): the race goes on, unless you were killed meanwhile
		if(m_Running && (GameClient()->m_aClients[LocalId].m_Team == TEAM_SPECTATORS || m_aKillTick[LocalId] > m_RunStartTick))
			EndRun(false);
	}
	else if(RaceKnown && RaceTick != m_LastRaceTick)
	{
		if(m_Running)
			EndRun(false);
		SHeldRun &Held = m_aHeldRuns[Conn];
		if(Held.m_Valid && RaceTick >= 0 && Held.m_StartTick == RaceTick && Held.m_Team == Team)
		{
			StartRun(RaceTick);
			m_Current = Held.m_Run;
			Held = SHeldRun();
		}
		else
		{
			CommitHeldRun(Conn);
			if(RaceTick >= 0 && InTeam)
				StartRun(RaceTick);
		}
		m_LastRaceTick = RaceTick;
	}
	if(!InTeam)
		return;

	const int TickSpeed = std::max(1, Client()->GameTickSpeed());
	const int ConfirmTicks = (7 * TickSpeed + 9) / 10; // 0.7 s unfrozen and alive: the save is sure
	const auto Tracked = [&](int ClientId) {
		return GameClient()->m_Snap.m_aCharacters[ClientId].m_Active && GameClient()->m_Teams.Team(ClientId) == Team;
	};
	// who can save and whose falls count: the team; in team 0 only you
	const auto Counted = [&](int ClientId) { return !Solo || ClientId == LocalId; };
	const auto Credit = [&](int ClientId) -> SPlayer * { return m_Running && Counted(ClientId) ? Player(ClientId) : nullptr; };
	const auto Hooking = [&](int Actor, int Target) {
		const auto &Cur = GameClient()->m_Snap.m_aCharacters[Actor].m_Cur;
		return Actor != Target && Tracked(Actor) && Counted(Actor) && Cur.m_HookedPlayer == Target && Cur.m_HookState == HOOK_GRABBED;
	};

	// hammer swings: the server tick of the last one of everybody; and a row for every member
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(!Tracked(i))
			continue;
		const auto &Cur = GameClient()->m_Snap.m_aCharacters[i].m_Cur;
		if(Cur.m_AttackTick != m_aLastAttackTick[i])
		{
			if(m_aLastAttackTick[i] >= 0 && Cur.m_Weapon == WEAPON_HAMMER)
				m_aHammerAttackTick[i] = Cur.m_AttackTick;
			m_aLastAttackTick[i] = Cur.m_AttackTick;
		}
		if(m_Running && Counted(i))
			Player(i);
	}

	for(int Target = 0; Target < MAX_CLIENTS; ++Target)
	{
		STrack &Track = m_aTrack[Target];
		const auto &Char = GameClient()->m_Snap.m_aCharacters[Target];
		if(!Tracked(Target) || !Char.m_HasExtendedData)
		{
			// died right after the unfreeze: no save
			if(Track.m_Valid && Track.m_Problem && Track.m_Restored && Track.m_Credited)
				CreditSave(Track, Target, -1);
			// gone (killed) while frozen and not out yet: a fall
			if(Track.m_Valid && Track.m_Problem && !Track.m_Restored && !Track.m_FallCounted)
				if(SPlayer *pPlayer = Credit(Target))
					pPlayer->m_Freezes++;
			Track = STrack();
			continue;
		}

		// frozen like the server has it: deep, live, or the end of the freeze still to come
		const auto &Data = GameClient()->m_aClients[Target];
		const bool Deep = Data.m_DeepFrozen;
		const bool Frozen = Deep || Data.m_LiveFrozen || Data.m_FreezeEnd > Tick;
		const int FreezeStart = Char.m_ExtendedData.m_FreezeStart;
		const vec2 Pos((float)Char.m_Cur.m_X, (float)Char.m_Cur.m_Y);
		const vec2 Vel((float)Char.m_Cur.m_VelX, (float)Char.m_Cur.m_VelY);

		if(Frozen)
		{
			// a new freeze (also: frozen again before the save was sure, that save does not count)
			if(!Track.m_Problem || Track.m_Restored)
			{
				if(Track.m_Problem && Track.m_Restored && Track.m_Credited)
					CreditSave(Track, Target, -1);
				Track.m_Problem = true;
				Track.m_Credited = false;
				Track.m_CreditedFall = false;
				Track.m_FallCounted = false;
				Track.m_Refreshed = false;
				Track.m_Restored = false;
				Track.m_Saver = -1;
				Track.m_Aled = false;
				Track.m_vInteractions.clear();
			}
			// the freeze got refreshed while frozen: he is stuck in freeze, a fall
			else if(Track.m_Valid && Track.m_Frozen &&
				((FreezeStart >= 0 && Track.m_FreezeStart >= 0 && FreezeStart > Track.m_FreezeStart) ||
					(Data.m_FreezeEnd > 0 && Track.m_FreezeEnd > 0 && Data.m_FreezeEnd > Track.m_FreezeEnd)))
			{
				Track.m_Refreshed = true;
				if(!Track.m_FallCounted)
				{
					Track.m_FallCounted = true;
					if(SPlayer *pPlayer = Credit(Target))
						pPlayer->m_Freezes++;
				}
			}

			// teammates holding him with the hook
			for(int Actor = 0; Actor < MAX_CLIENTS; ++Actor)
			{
				if(!Hooking(Actor, Target))
					continue;
				auto It = std::find_if(Track.m_vInteractions.begin(), Track.m_vInteractions.end(), [&](const SInteraction &I) { return I.m_Actor == Actor; });
				if(It == Track.m_vInteractions.end())
				{
					SInteraction New;
					New.m_Actor = Actor;
					New.m_FirstTick = Tick;
					New.m_BasePos = Pos;
					New.m_BaseVel = Vel;
					New.m_WasSafe = Track.m_vInteractions.empty() && WouldGetOutAlone(Track, Team);
					Track.m_vInteractions.push_back(New);
					It = Track.m_vInteractions.end() - 1;
				}
				It->m_LastTick = Tick;
			}
			for(SInteraction &Interaction : Track.m_vInteractions)
			{
				if(!Interaction.m_Moved && Tick > Interaction.m_FirstTick && (Pos != Interaction.m_BasePos || Vel != Interaction.m_BaseVel))
				{
					Interaction.m_Moved = true;
					Interaction.m_MovedTick = Tick;
				}
			}
		}
		else if(Track.m_Problem)
		{
			if(!Track.m_Restored)
			{
				// the first unfrozen snapshot: a hook seen only now still counts (against the last frozen state)
				for(int Actor = 0; Actor < MAX_CLIENTS; ++Actor)
				{
					if(!Hooking(Actor, Target))
						continue;
					if(std::none_of(Track.m_vInteractions.begin(), Track.m_vInteractions.end(), [&](const SInteraction &I) { return I.m_Actor == Actor; }))
					{
						SInteraction New;
						New.m_Actor = Actor;
						New.m_FirstTick = Tick - 1;
						New.m_LastTick = Tick;
						New.m_BasePos = Track.m_Pos;
						New.m_BaseVel = Track.m_Vel;
						New.m_WasSafe = Track.m_vInteractions.empty() && WouldGetOutAlone(Track, Team);
						Track.m_vInteractions.push_back(New);
					}
				}
				for(SInteraction &Interaction : Track.m_vInteractions)
				{
					if(!Interaction.m_Moved && (Pos != Interaction.m_BasePos || Vel != Interaction.m_BaseVel))
					{
						Interaction.m_Moved = true;
						Interaction.m_MovedTick = Tick;
					}
				}
				Track.m_Restored = true;
				Track.m_RestoreTick = Tick;

				// the saver: whose hook moved him first (not a touch of one who was getting out alone)
				const SInteraction *pBest = nullptr;
				for(const SInteraction &Interaction : Track.m_vInteractions)
				{
					if(!Interaction.m_Moved || Interaction.m_WasSafe)
						continue;
					if(!pBest || Interaction.m_MovedTick < pBest->m_MovedTick ||
						(Interaction.m_MovedTick == pBest->m_MovedTick && Interaction.m_LastTick > pBest->m_LastTick))
						pBest = &Interaction;
				}
				// where both were just before the unfreeze
				const vec2 TargetPrev((float)Char.m_Prev.m_X, (float)Char.m_Prev.m_Y);
				const auto ActorPrev = [&](int Actor) {
					const auto &ActorChar = GameClient()->m_Snap.m_aCharacters[Actor];
					return vec2((float)ActorChar.m_Prev.m_X, (float)ActorChar.m_Prev.m_Y);
				};
				// a hammer swing right before the unfreeze: 0..2 ticks, or since the last snapshot when they come slower
				const int HammerWindow = std::max(2, Tick - Track.m_Tick + 1);
				const auto HammeredJustNow = [&](int Actor) {
					const int HammerTick = m_aHammerAttackTick[Actor];
					return HammerTick >= 0 && HammerTick <= Tick && Tick - HammerTick <= HammerWindow;
				};
				const auto IsAled = [&](int Actor) {
					return HammeredJustNow(Actor) && AledGeometry(ActorPrev(Actor), TargetPrev, Team);
				};

				// the hammer unfreezes a tee (also through freeze, the server does not check walls of freeze): a
				// teammate who swung it right now close enough to hit him, no solid wall between them
				int Hammerer = -1;
				float HammererDist = 0.0f;
				for(int Actor = 0; Actor < MAX_CLIENTS; ++Actor)
				{
					if(Actor == Target || !Tracked(Actor) || !Counted(Actor) || !HammeredJustNow(Actor))
						continue;
					const auto &ActorChar = GameClient()->m_Snap.m_aCharacters[Actor];
					const vec2 ActorCur((float)ActorChar.m_Cur.m_X, (float)ActorChar.m_Cur.m_Y);
					const float Dist = std::min(distance(ActorPrev(Actor), TargetPrev), distance(ActorCur, Pos));
					// hammer reach: the hit point is 21 in front of him, a tee within 14 + 28 of it is hit
					if(Dist > 70.0f || GameClient()->Collision()->IntersectLine(ActorPrev(Actor), TargetPrev, nullptr, nullptr))
						continue;
					if(Hammerer < 0 || Dist < HammererDist)
					{
						Hammerer = Actor;
						HammererDist = Dist;
					}
				}

				if(pBest)
				{
					Track.m_Saver = pBest->m_Actor;
					// an aled: his hammer 0..2 ticks before the unfreeze, through a freeze barrier
					Track.m_Aled = IsAled(Track.m_Saver);
				}
				if(Hammerer >= 0 && !Track.m_Aled)
				{
					const bool HammerAled = IsAled(Hammerer);
					// his hammer through the freeze unfroze him: an aled; a hammer alone: a save unless he was
					// getting out alone anyway
					if(HammerAled || (!pBest && !WouldGetOutAlone(Track, Team)))
					{
						Track.m_Saver = Hammerer;
						Track.m_Aled = HammerAled;
					}
				}
				if(Track.m_Saver < 0)
					Track.m_Problem = false; // he got out alone
			}
			if(Track.m_Problem && Track.m_Saver >= 0)
			{
				// shown right away once he is off the freeze (a hammer in freeze unfreezes only for a tick), taken
				// back if he does not stay out
				bool TouchesFreeze = false;
				for(float dx : {-14.0f, 14.0f})
					for(float dy : {-14.0f, 14.0f})
						TouchesFreeze = TouchesFreeze || IsFreezeTile((int)std::floor((Pos.x + dx) / 32.0f), (int)std::floor((Pos.y + dy) / 32.0f), Team);
				const bool Sure = Tick - Track.m_RestoreTick >= ConfirmTicks;
				if(!Track.m_Credited && (!TouchesFreeze || Sure))
					CreditSave(Track, Target, 1);
				if(Sure)
				{
					// sure now: the save stays
					Track.m_Problem = false;
					Track.m_Credited = false;
				}
			}
		}

		Track.m_Valid = true;
		Track.m_Tick = Tick;
		Track.m_Frozen = Frozen;
		Track.m_Deep = Deep;
		Track.m_FreezeStart = FreezeStart;
		Track.m_FreezeEnd = Data.m_FreezeEnd;
		Track.m_Pos = Pos;
		Track.m_Vel = Vel;
	}
}

bool CRunStats::IsFreezeTile(int TileX, int TileY, int Team) const
{
	const CCollision *pCollision = GameClient()->Collision();
	if(TileX < 0 || TileY < 0 || TileX >= pCollision->GetWidth() || TileY >= pCollision->GetHeight())
		return false;
	const int Index = TileY * pCollision->GetWidth() + TileX;
	const auto Freeze = [](int Tile) { return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE; };
	if(Freeze(pCollision->GetTileIndex(Index)) || Freeze(pCollision->GetFrontTileIndex(Index)))
		return true;
	// switch freeze: only while it is on for the team
	const CSwitchTile *pSwitch = pCollision->SwitchLayer();
	if(pSwitch && Freeze(pSwitch[Index].m_Type))
	{
		const int Number = pSwitch[Index].m_Number;
		if(Number == 0 || Team == TEAM_SUPER)
			return true;
		const auto &vSwitchers = GameClient()->Switchers();
		return Number > 0 && Number < (int)vSwitchers.size() && Team >= 0 && Team < NUM_DDRACE_TEAMS && vSwitchers[Number].m_aStatus[Team];
	}
	return false;
}

// a frozen player who gets out alone: an ordinary freeze running out, standing still on a block, no freeze
// around him (a hook then is no save)
bool CRunStats::WouldGetOutAlone(const STrack &Track, int Team) const
{
	if(!Track.m_Valid || !Track.m_Frozen || Track.m_Deep || Track.m_Refreshed || Track.m_FreezeEnd <= 0)
		return false;
	const CCollision *pCollision = GameClient()->Collision();
	constexpr float Half = 14.0f; // half the size of a tee
	const vec2 Pos = Track.m_Pos;
	if(!pCollision->CheckPoint(Pos.x + Half, Pos.y + Half + 5.0f) && !pCollision->CheckPoint(Pos.x - Half, Pos.y + Half + 5.0f))
		return false; // not on a block
	if(length(Track.m_Vel) > 256.0f)
		return false; // still moving (velocity is in 1/256)
	for(float dx : {-Half, Half})
		for(float dy : {-Half, Half})
			if(IsFreezeTile((int)std::floor((Pos.x + dx) / 32.0f), (int)std::floor((Pos.y + dy) / 32.0f), Team))
				return false;
	return true;
}

// a freeze barrier between the saver and the saved, on the line of tiles from one to the other (looked at in a
// small window around them); neither of them in freeze. Valid: a thin vertical or horizontal freeze wall with
// them on opposite sides, a diagonal freeze line, or a freeze pinch at a diagonal step of the line
bool CRunStats::AledGeometry(vec2 ActorPos, vec2 TargetPos, int Team) const
{
	const CCollision *pCollision = GameClient()->Collision();
	const int Width = pCollision->GetWidth(), Height = pCollision->GetHeight();
	const int ax = (int)std::floor(ActorPos.x / 32.0f), ay = (int)std::floor(ActorPos.y / 32.0f);
	const int tx = (int)std::floor(TargetPos.x / 32.0f), ty = (int)std::floor(TargetPos.y / 32.0f);
	if(ax < 0 || ay < 0 || tx < 0 || ty < 0 || ax >= Width || tx >= Width || ay >= Height || ty >= Height)
		return false;

	constexpr int Radius = 2;
	constexpr int MaxReads = 64;
	const int MinX = std::max(0, std::min(ax, tx) - Radius), MaxX = std::min(Width - 1, std::max(ax, tx) + Radius);
	const int MinY = std::max(0, std::min(ay, ty) - Radius), MaxY = std::min(Height - 1, std::max(ay, ty) + Radius);
	const int WinW = MaxX - MinX + 1, WinH = MaxY - MinY + 1;
	if(WinW <= 0 || WinH <= 0 || WinW * WinH > MaxReads)
		return false; // too far apart
	bool aGrid[MaxReads] = {};
	for(int y = MinY; y <= MaxY; ++y)
		for(int x = MinX; x <= MaxX; ++x)
			aGrid[(y - MinY) * WinW + (x - MinX)] = IsFreezeTile(x, y, Team);
	const auto Has = [&](int x, int y) {
		return x >= MinX && x <= MaxX && y >= MinY && y <= MaxY && aGrid[(y - MinY) * WinW + (x - MinX)];
	};
	if(Has(ax, ay) || Has(tx, ty))
		return false;

	// along the line of tiles
	const int dx = absolute(tx - ax), dy = absolute(ty - ay);
	const int sx = tx < ax ? -1 : 1, sy = ty < ay ? -1 : 1;
	int Err = dx - dy;
	int x = ax, y = ay;
	int aBetweenX[MaxReads], aBetweenY[MaxReads];
	int NumBetween = 0;
	int bMinX = 1 << 30, bMaxX = -(1 << 30), bMinY = 1 << 30, bMaxY = -(1 << 30);
	bool Pinch = false;
	int PinchAX = 0, PinchAY = 0, PinchBX = 0, PinchBY = 0;
	for(int Step = 0; Step < 128; ++Step)
	{
		const bool End = (x == ax && y == ay) || (x == tx && y == ty);
		if(!End && Has(x, y) && NumBetween < MaxReads)
		{
			aBetweenX[NumBetween] = x;
			aBetweenY[NumBetween] = y;
			NumBetween++;
			bMinX = std::min(bMinX, x);
			bMaxX = std::max(bMaxX, x);
			bMinY = std::min(bMinY, y);
			bMaxY = std::max(bMaxY, y);
		}
		if(x == tx && y == ty)
			break;
		const int PrevX = x, PrevY = y;
		const int Err2 = 2 * Err;
		if(Err2 > -dy)
		{
			Err -= dy;
			x += sx;
		}
		if(Err2 < dx)
		{
			Err += dx;
			y += sy;
		}
		// a diagonal step between two freeze tiles
		if(x != PrevX && y != PrevY && Has(PrevX + sx, PrevY) && Has(PrevX, PrevY + sy))
		{
			Pinch = true;
			PinchAX = PrevX + sx;
			PinchAY = PrevY;
			PinchBX = PrevX;
			PinchBY = PrevY + sy;
		}
	}
	if(x != tx || y != ty)
		return false;

	if(Pinch)
	{
		// only that pinch: no other freeze around (out of the box between them)
		for(int yy = MinY; yy <= MaxY; ++yy)
			for(int xx = MinX; xx <= MaxX; ++xx)
			{
				if(!Has(xx, yy) || (xx == PinchAX && yy == PinchAY) || (xx == PinchBX && yy == PinchBY))
					continue;
				const bool InBox = xx >= std::min(ax, tx) && xx <= std::max(ax, tx) && yy >= std::min(ay, ty) && yy <= std::max(ay, ty);
				if(!InBox)
					return false;
			}
		return true;
	}
	if(NumBetween == 0)
		return false;

	// which way the freeze between them goes
	bool Vertical = false, Horizontal = false, Diagonal = false;
	for(int i = 0; i < NumBetween; ++i)
	{
		const int bx = aBetweenX[i], by = aBetweenY[i];
		Vertical = Vertical || Has(bx, by - 1) || Has(bx, by + 1);
		Horizontal = Horizontal || Has(bx - 1, by) || Has(bx + 1, by);
		Diagonal = Diagonal || (Has(bx - 1, by - 1) && Has(bx + 1, by + 1)) || (Has(bx - 1, by + 1) && Has(bx + 1, by - 1));
	}
	const bool AcrossX = (ax < bMinX && tx > bMaxX) || (ax > bMaxX && tx < bMinX);
	const bool AcrossY = (ay < bMinY && ty > bMaxY) || (ay > bMaxY && ty < bMinY);
	if(Diagonal)
		return !Vertical && !Horizontal;
	if(Vertical && !Horizontal)
		return AcrossX;
	if(Horizontal && !Vertical)
		return AcrossY;
	return false;
}

// ---- history ------------------------------------------------------------------------------------

static std::string CleanField(const std::string &Text)
{
	std::string Out = Text;
	for(char &c : Out)
		if(c == '\t' || c == '\n' || c == '\r')
			c = ' ';
	return Out;
}

std::string CRunStats::RunLine(const SRun &Run)
{
	std::string Line = "1\t" + std::to_string(Run.m_StartTime) + "\t" + std::to_string(Run.m_DurationMs) + "\t" + (Run.m_Finished ? "1" : "0") + "\t" + CleanField(Run.m_Map) + "\t" + std::to_string(Run.m_vPlayers.size());
	for(const SPlayer &Player : Run.m_vPlayers)
		Line += "\t" + CleanField(Player.m_Name) + "\t" + std::to_string(Player.m_Saves) + "\t" + std::to_string(Player.m_Aleds) + "\t" + std::to_string(Player.m_Freezes);
	return Line + "\n";
}

void CRunStats::AppendHistory(const SRun &Run)
{
	IOHANDLE File = Storage()->OpenFile(RUNS_FILE, IOFLAG_APPEND, IStorage::TYPE_SAVE);
	if(!File)
		return;
	const std::string Line = RunLine(Run);
	io_write(File, Line.c_str(), Line.size());
	io_close(File);
}

void CRunStats::SaveHistory()
{
	IOHANDLE File = Storage()->OpenFile(RUNS_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;
	for(const SRun &Run : m_vHistory)
	{
		const std::string Line = RunLine(Run);
		io_write(File, Line.c_str(), Line.size());
	}
	io_close(File);
}

void CRunStats::DeleteRun(size_t Index)
{
	if(Index >= m_vHistory.size())
		return;
	m_vHistory.erase(m_vHistory.begin() + Index);
	SaveHistory();
}

void CRunStats::ClearHistory()
{
	m_vHistory.clear();
	SaveHistory();
}

void CRunStats::LoadHistory()
{
	m_vHistory.clear();
	char *pText = Storage()->ReadFileStr(RUNS_FILE, IStorage::TYPE_SAVE);
	if(!pText)
		return;
	const char *pLine = pText;
	while(pLine && *pLine)
	{
		const char *pEnd = str_find(pLine, "\n");
		const std::string Line(pLine, pEnd ? (size_t)(pEnd - pLine) : (size_t)str_length(pLine));
		pLine = pEnd ? pEnd + 1 : nullptr;

		std::vector<std::string> vFields;
		size_t Start = 0;
		while(true)
		{
			const size_t Tab = Line.find('\t', Start);
			vFields.push_back(Line.substr(Start, Tab == std::string::npos ? std::string::npos : Tab - Start));
			if(Tab == std::string::npos)
				break;
			Start = Tab + 1;
		}
		if(vFields.size() < 6 || vFields[0] != "1")
			continue;
		SRun Run;
		Run.m_StartTime = std::strtoll(vFields[1].c_str(), nullptr, 10);
		Run.m_DurationMs = std::atoi(vFields[2].c_str());
		Run.m_Finished = vFields[3] == "1";
		Run.m_Map = vFields[4];
		const int NumPlayers = std::atoi(vFields[5].c_str());
		for(int i = 0; i < NumPlayers && 6 + i * 4 + 3 < (int)vFields.size(); ++i)
		{
			SPlayer Player;
			Player.m_Name = vFields[6 + i * 4];
			Player.m_Saves = std::atoi(vFields[7 + i * 4].c_str());
			Player.m_Aleds = std::atoi(vFields[8 + i * 4].c_str());
			Player.m_Freezes = std::atoi(vFields[9 + i * 4].c_str());
			Run.m_vPlayers.push_back(Player);
		}
		m_vHistory.push_back(Run);
	}
	free(pText);
}

// ---- HUD ----------------------------------------------------------------------------------------

const CRunStats::SRun *CRunStats::ShownRun(bool ForcePreview) const
{
	if(ForcePreview)
	{
		static SRun s_Preview;
		if(s_Preview.m_vPlayers.empty())
		{
			s_Preview.m_DurationMs = 83000;
			s_Preview.m_vPlayers = {{"Freedom", 4, 1, 2}, {"Partner", 2, 0, 5}, {"Third one", 1, 0, 3}};
		}
		return &s_Preview;
	}
	if(!g_Config.m_FcRunStats || !m_OnGores || Client()->State() != IClient::STATE_ONLINE || !(m_Team >= TEAM_FLOCK && m_Team < TEAM_SUPER))
		return nullptr;
	if(m_Current.m_vPlayers.empty())
		return nullptr;
	return &m_Current;
}

static constexpr float ROW_H = 6.5f;
static constexpr float FONT = 4.6f;
static constexpr float PAD = 3.5f;
static constexpr float NAME_W = 44.0f;
static constexpr float COL_W = 12.0f;

CUIRect CRunStats::GetRect(bool ForcePreview) const
{
	const SRun *pRun = ShownRun(ForcePreview);
	if(!pRun || (!ForcePreview && !HudLayout::IsEnabled(HudLayout::MODULE_RUN_STATS)))
		return {};
	const float HudHeight = HudLayout::CANVAS_HEIGHT;
	const float HudWidth = HudHeight * Graphics()->ScreenAspect();
	const auto Layout = HudLayout::Get(HudLayout::MODULE_RUN_STATS, HudWidth, HudHeight);
	const float Scale = std::clamp(Layout.m_Scale / 100.0f, 0.25f, 3.0f);
	CUIRect Rect;
	Rect.w = (PAD * 2.0f + NAME_W + COL_W * 3.0f) * Scale;
	Rect.h = (PAD * 2.0f + ROW_H * (1 + (float)pRun->m_vPlayers.size())) * Scale;
	Rect.x = std::clamp(Layout.m_X, 0.0f, std::max(0.0f, HudWidth - Rect.w));
	Rect.y = std::clamp(Layout.m_Y, 0.0f, std::max(0.0f, HudHeight - Rect.h));
	return Rect;
}

void CRunStats::OnRender()
{
	Render(false);
}

void CRunStats::Render(bool ForcePreview)
{
	const SRun *pRun = ShownRun(ForcePreview);
	const CUIRect Rect = GetRect(ForcePreview);
	if(!pRun || Rect.w <= 0.0f)
		return;
	if(!ForcePreview && (HudLayout::MenuFade() <= 0.0f || (g_Config.m_ClFocusMode && g_Config.m_ClFocusModeHideHud)))
		return;

	const float HudHeight = HudLayout::CANVAS_HEIGHT;
	const float HudWidth = HudHeight * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(HudWidth, HudHeight);
	const auto Layout = HudLayout::Get(HudLayout::MODULE_RUN_STATS, HudWidth, HudHeight);
	const float Scale = std::clamp(Layout.m_Scale / 100.0f, 0.25f, 3.0f);
	const float Alpha = HudLayout::AlphaFactor(HudLayout::MODULE_RUN_STATS) * (ForcePreview ? 1.0f : HudLayout::MenuFade());
	const bool Russian = str_find_nocase(g_Config.m_ClLanguagefile, "russian") != nullptr;

	if(Layout.m_BackgroundEnabled)
	{
		const ColorRGBA Background = color_cast<ColorRGBA>(ColorHSLA(Layout.m_BackgroundColor, true)).WithMultipliedAlpha(Alpha);
		const int Corners = HudLayout::BackgroundCorners(IGraphics::CORNER_ALL, Rect.x, Rect.y, Rect.w, Rect.h, HudWidth, HudHeight);
		Graphics()->DrawRect(Rect.x, Rect.y, Rect.w, Rect.h, Background, Corners, 3.0f * Scale);
	}

	const float Font = FONT * Scale;
	const float RowH = ROW_H * Scale;
	const float X = Rect.x + PAD * Scale;
	float Y = Rect.y + PAD * Scale;
	const float ColX = X + NAME_W * Scale;
	const float ColW = COL_W * Scale;
	const auto RightText = [&](float ColLeft, float RowY, const char *pText, float Size) {
		const float W = TextRender()->TextWidth(Size, pText, -1, -1.0f);
		TextRender()->Text(ColLeft + ColW - W, RowY + (RowH - Size) / 2.0f, Size, pText, -1.0f);
	};

	// header: the time of the run and the columns
	const int Seconds = (m_Running && !ForcePreview ? (int)((int64_t)(Client()->GameTick(g_Config.m_ClDummy) - m_RunStartTick) / std::max(1, Client()->GameTickSpeed())) : pRun->m_DurationMs / 1000);
	char aHeader[64];
	const char *pState = ForcePreview || m_Running ? (Russian ? "Забег" : "Run") : (pRun->m_Finished ? (Russian ? "Финиш" : "Finish") : (Russian ? "Ресет" : "Reset"));
	str_format(aHeader, sizeof(aHeader), "%s %02d:%02d", pState, Seconds / 60, Seconds % 60);
	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.65f * Alpha);
	TextRender()->Text(X, Y + (RowH - Font * 0.9f) / 2.0f, Font * 0.9f, aHeader, -1.0f);
	const char *apColumns[3] = {Russian ? "сейв" : "save", Russian ? "алед" : "aled", Russian ? "фриз" : "frz"};
	for(int c = 0; c < 3; ++c)
		RightText(ColX + ColW * c, Y, apColumns[c], Font * 0.75f);
	Y += RowH;

	static const ColorRGBA s_aColumnColors[3] = {ColorRGBA(0.55f, 1.0f, 0.6f, 1.0f), ColorRGBA(1.0f, 0.82f, 0.35f, 1.0f), ColorRGBA(0.6f, 0.82f, 1.0f, 1.0f)};
	for(const SPlayer &Player : pRun->m_vPlayers)
	{
		// the name, cut to its column
		std::string Name = Player.m_Name;
		while(!Name.empty() && TextRender()->TextWidth(Font, Name.c_str(), -1, -1.0f) > NAME_W * Scale - 2.0f * Scale)
		{
			Name.pop_back();
			while(!Name.empty() && ((unsigned char)Name.back() & 0xC0) == 0x80)
				Name.pop_back(); // whole UTF-8 characters
		}
		if(Name.size() < Player.m_Name.size())
			Name += "…";
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.92f * Alpha);
		TextRender()->Text(X, Y + (RowH - Font) / 2.0f, Font, Name.c_str(), -1.0f);
		const int aValues[3] = {Player.m_Saves, Player.m_Aleds, Player.m_Freezes};
		for(int c = 0; c < 3; ++c)
		{
			char aValue[16];
			str_format(aValue, sizeof(aValue), "%d", aValues[c]);
			TextRender()->TextColor(s_aColumnColors[c].WithAlpha((aValues[c] > 0 ? 1.0f : 0.4f) * Alpha));
			RightText(ColX + ColW * c, Y, aValue, Font);
		}
		Y += RowH;
	}
	TextRender()->TextColor(TextRender()->DefaultTextColor());
}
