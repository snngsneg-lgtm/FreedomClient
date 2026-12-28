#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_RUN_STATS_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_RUN_STATS_H

#include <base/color.h>

#include <engine/client/enums.h>
#include <engine/shared/protocol.h>

#include <game/client/component.h>
#include <game/client/ui_rect.h>

#include <cstdint>
#include <string>
#include <vector>

// Freedom: run statistics (fc_run_stats), only on Gores servers; in a team for everyone of it, in team 0 only for you. A run starts when the race
// starts (crossing the start line) and ends with the reset (kill), the finish or leaving.
// The counting follows the method of the Impact system of AMF Client (an own implementation of it):
// - save: a teammate held a frozen player with his hook and the hook moved him, or his hammer unfroze him (the
//   server unfreezes a hammered tee), then he got unfrozen; a player who was going to get out alone, standing on a
//   block, is not saved. The save is shown right at the unfreeze and taken back when he is frozen again or dies
//   within 0.7 s;
// - aled: such a save where the saver's hammer hit came 0..2 ticks before the unfreeze, through a freeze barrier
//   between them (neither of them on freeze, on opposite sides of it, or a diagonal freeze pinch);
// - fall: a freeze that did not end by itself: stuck in freeze (the freeze got refreshed), killed while
//   frozen, or saved by a teammate.
// Looking around (/spec, /pause) does not end a run, and switching to the dummy only holds it.
// The current run is shown on the HUD (a HUD editor module), finished runs are kept in
// freedom_runs.txt for the run history, and your own totals give your title.
class CRunStats : public CComponent
{
public:
	struct SPlayer
	{
		std::string m_Name;
		int m_Saves = 0;
		int m_Aleds = 0;
		int m_Freezes = 0;
	};
	struct SRun
	{
		int64_t m_StartTime = 0; // unix time
		int m_DurationMs = 0;
		bool m_Finished = false;
		std::string m_Map;
		std::vector<SPlayer> m_vPlayers;
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnReset() override;
	void OnNewSnapshot() override;
	void OnMessage(int MsgType, void *pRawMsg) override;
	void OnStateChange(int NewState, int OldState) override;
	void OnRender() override;

	const std::vector<SRun> &History() const { return m_vHistory; }
	void DeleteRun(size_t Index);
	void ClearHistory();
	bool InRun() const { return m_Running; }

	// titles: your score and the title for a score (0 noob .. NUM_TITLES - 1)
	enum
	{
		NUM_TITLES = 7,
	};
	static int TitleForScore(int Score);
	static const char *TitleName(int Title, bool Russian);
	static ColorRGBA TitleColor(int Title);
	int OwnTitle() const;

	// HUD
	CUIRect GetHudEditorRect() const { return GetRect(true); }
	void RenderPreview() { Render(true); }

private:
	bool m_OnGores = false; // looked at with every snapshot
	bool IsGoresServer() const;
	bool m_Running = false;
	SRun m_Current;
	int m_RunStartTick = -1;
	int m_LastRaceTick = -1;
	int m_Team = 0;
	int m_Conn = 0; // the connection (you or your dummy) that is looked at
	int m_LastTick = 0; // the last snapshot
	std::string m_OwnName;
	// the run of the connection you switched away from: goes on when you come back in the same race
	struct SHeldRun
	{
		bool m_Valid = false;
		SRun m_Run;
		std::string m_OwnName;
		int m_StartTick = -1;
		int m_Team = 0;
	};
	SHeldRun m_aHeldRuns[NUM_DUMMIES];
	int m_aKillTick[MAX_CLIENTS]; // when somebody was killed, -1000 never
	int m_RunSerial = 0; // counts the runs: a save is taken back only in the run it was counted in
	int m_aPlayerIndex[MAX_CLIENTS]; // client id -> index in m_Current.m_vPlayers, -1 none

	// a teammate holding a frozen player with his hook
	struct SInteraction
	{
		int m_Actor = -1;
		int m_FirstTick = -1;
		int m_LastTick = -1;
		vec2 m_BasePos = vec2(0.0f, 0.0f); // the frozen player when it started
		vec2 m_BaseVel = vec2(0.0f, 0.0f);
		bool m_Moved = false; // the frozen player moved since
		int m_MovedTick = -1;
		bool m_WasSafe = false; // he was going to get out alone anyway
	};
	// a player: his last snapshot and his current freeze (problem) episode
	struct STrack
	{
		bool m_Valid = false;
		int m_Tick = -1; // of the snapshot below
		bool m_Frozen = false;
		bool m_Deep = false;
		int m_FreezeStart = -1;
		int m_FreezeEnd = 0;
		vec2 m_Pos = vec2(0.0f, 0.0f);
		vec2 m_Vel = vec2(0.0f, 0.0f);
		bool m_Problem = false;
		bool m_FallCounted = false;
		bool m_Refreshed = false;
		bool m_Restored = false;
		int m_RestoreTick = -1;
		int m_Saver = -1;
		bool m_Aled = false;
		// the save is counted at the unfreeze; until it is sure (0.7 s) it can be taken back
		bool m_Credited = false;
		bool m_CreditedFall = false;
		int m_CreditRun = -1;
		std::vector<SInteraction> m_vInteractions;
	};
	STrack m_aTrack[MAX_CLIENTS];
	int m_aLastAttackTick[MAX_CLIENTS];
	int m_aHammerAttackTick[MAX_CLIENTS];
	bool IsFreezeTile(int TileX, int TileY, int Team) const;
	bool WouldGetOutAlone(const STrack &Track, int Team) const;
	bool AledGeometry(vec2 ActorPos, vec2 TargetPos, int Team) const;
	void CreditSave(STrack &Track, int Target, int Sign);

	std::vector<SRun> m_vHistory;

	void StartRun(int Tick);
	void EndRun(bool Finished);
	void HoldRun();
	void CommitRun(const SRun &Run, const std::string &OwnName);
	void CommitHeldRun(int Conn);
	int RunDurationMs() const;
	SPlayer *Player(int ClientId);
	void ResetTracking();
	void LoadHistory();
	void AppendHistory(const SRun &Run);
	void SaveHistory();
	static std::string RunLine(const SRun &Run);

	CUIRect GetRect(bool ForcePreview) const;
	void Render(bool ForcePreview);
	const SRun *ShownRun(bool ForcePreview) const;
};

#endif
