/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_PROCESS_PRIORITY_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_PROCESS_PRIORITY_H

#include <engine/console.h>

#include <game/client/component.h>

#include <atomic>
#include <cstdint>
#include <unordered_set>

class CProcessPriority : public CComponent
{
	int Sizeof() const override { return sizeof(*this); }

	static void ConchainDDNetProcessPriority(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConchainDiscordProcessPriority(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void DiscordPriorityThread(void *pUserData);

	// Discord raises its own priority again, so it is re-checked periodically
	std::atomic<int64_t> m_DiscordPriorityDelay{0};
	std::atomic_bool m_DiscordPriorityThreadRunning{false};
	void *m_pDiscordPriorityThread = nullptr;
	int m_LastDiscordSetting = -1;
	// Discord processes Windows does not let us change (elevated ones): not tried again, logged once
	// (only the priority thread touches it, and only one runs at a time)
	std::unordered_set<unsigned long> m_DiscordDeniedPids;

	// -1 = not applied yet, otherwise the last applied fc_high_process_priority value
	int m_AppliedHighPriority = -1;
	int64_t m_NextHighPriorityCheck = 0;

	void SetDiscordProcessesNormalPriority();
	bool IsDDNetPriorityApplied(bool High) const;

	void OnInit() override;
	void OnRender() override;
	void OnShutdown() override;
	void OnConsoleInit() override;

public:
	void SetDDNetProcessPriority(bool Set);
	void StartDiscordPriorityThread();
};

#endif
