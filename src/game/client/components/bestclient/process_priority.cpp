/* Copyright © 2026 BestProject Team */
#include "process_priority.h"

#include <base/log.h>
#include <base/mem.h>
#include <base/thread.h>
#include <base/time.h>

#include <engine/shared/config.h>

#if defined(CONF_FAMILY_WINDOWS)
#include <Windows.h>
#include <TlHelp32.h>
#include <processthreadsapi.h>

static bool IsDiscordProcessName(const wchar_t *pProcessName)
{
	return _wcsicmp(pProcessName, L"Discord.exe") == 0 ||
	       _wcsicmp(pProcessName, L"DiscordCanary.exe") == 0 ||
	       _wcsicmp(pProcessName, L"DiscordPTB.exe") == 0 ||
	       _wcsicmp(pProcessName, L"DiscordSystemHelper.exe") == 0;
}
#endif

bool CProcessPriority::IsDDNetPriorityApplied(bool High) const
{
#if defined(CONF_FAMILY_WINDOWS)
	const DWORD Wanted = High ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS;
	return GetPriorityClass(GetCurrentProcess()) == Wanted;
#else
	(void)High;
	return true;
#endif
}

void CProcessPriority::SetDDNetProcessPriority(bool Set)
{
#if defined(CONF_FAMILY_WINDOWS)
	if(!SetPriorityClass(GetCurrentProcess(), Set ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS))
	{
		log_error("freedomclient", "%s process priority failed (error %lu)", Set ? "Setting high" : "Resetting", GetLastError());
		return;
	}
	// The render thread calls this, give it a matching thread priority
	if(!SetThreadPriority(GetCurrentThread(), Set ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_NORMAL))
		log_error("freedomclient", "%s thread priority failed (error %lu)", Set ? "Setting high" : "Resetting", GetLastError());
#else
	(void)Set;
#endif
}

void CProcessPriority::DiscordPriorityThread(void *pUserData)
{
	CProcessPriority *pSelf = (CProcessPriority *)pUserData;
	pSelf->SetDiscordProcessesNormalPriority();
	pSelf->m_DiscordPriorityDelay.store(time_get() + time_freq() * 5);
	pSelf->m_DiscordPriorityThreadRunning.store(false);
}

void CProcessPriority::StartDiscordPriorityThread()
{
	if(m_DiscordPriorityThreadRunning.load())
		return;

	if(m_pDiscordPriorityThread)
	{
		thread_wait(m_pDiscordPriorityThread);
		m_pDiscordPriorityThread = nullptr;
	}

	m_DiscordPriorityDelay.store(0);
	m_DiscordPriorityThreadRunning.store(true);
	m_pDiscordPriorityThread = thread_init(DiscordPriorityThread, this, "discord-priority");
}

void CProcessPriority::SetDiscordProcessesNormalPriority()
{
#if defined(CONF_FAMILY_WINDOWS)
	HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if(hSnapshot == INVALID_HANDLE_VALUE)
	{
		log_error("freedomclient", "Failed to create process snapshot (error %lu)", GetLastError());
		return;
	}

	PROCESSENTRY32 Entry;
	mem_zero(&Entry, sizeof(Entry));
	Entry.dwSize = sizeof(Entry);

	int Changed = 0;
	int Failed = 0;

	if(Process32First(hSnapshot, &Entry))
	{
		do
		{
			if(!IsDiscordProcessName(Entry.szExeFile))
				continue;

			HANDLE hProcess = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, Entry.th32ProcessID);
			if(!hProcess)
				hProcess = OpenProcess(PROCESS_SET_INFORMATION, FALSE, Entry.th32ProcessID);
			if(!hProcess)
			{
				Failed++;
				continue;
			}

			// Only touch processes that are not normal already (Discord raises some of them)
			const DWORD Current = GetPriorityClass(hProcess);
			if(Current != NORMAL_PRIORITY_CLASS)
			{
				if(SetPriorityClass(hProcess, NORMAL_PRIORITY_CLASS))
					Changed++;
				else
					Failed++;
			}

			CloseHandle(hProcess);
		} while(Process32Next(hSnapshot, &Entry));
	}

	CloseHandle(hSnapshot);
	if(Changed > 0 || Failed > 0)
		log_info("freedomclient", "Discord process priority: set to normal=%d failed=%d", Changed, Failed);
#endif
}

void CProcessPriority::OnInit()
{
	m_AppliedHighPriority = -1;
	m_NextHighPriorityCheck = 0;
	m_LastDiscordSetting = -1;
}

void CProcessPriority::OnRender()
{
	// DDNet: apply as soon as the setting changes (the menu changes the variable directly)
	// and re-check every 2 seconds in case something reset the priority
	const int WantHigh = g_Config.m_FcHighProcessPriority ? 1 : 0;
	const int64_t Now = time_get();
	if(WantHigh != m_AppliedHighPriority || Now >= m_NextHighPriorityCheck)
	{
		m_NextHighPriorityCheck = Now + time_freq() * 2;
		// Only reset to normal if we were the ones raising it
		if(WantHigh || m_AppliedHighPriority == 1)
		{
			if(WantHigh != m_AppliedHighPriority || !IsDDNetPriorityApplied(WantHigh))
				SetDDNetProcessPriority(WantHigh);
		}
		m_AppliedHighPriority = WantHigh;
	}

	// Discord: right after enabling, then every 5 seconds
	const int WantDiscord = g_Config.m_FcDiscordNormalProcessPriority ? 1 : 0;
	if(WantDiscord && !m_DiscordPriorityThreadRunning.load() && (m_LastDiscordSetting != WantDiscord || m_DiscordPriorityDelay.load() < Now))
		StartDiscordPriorityThread();
	m_LastDiscordSetting = WantDiscord;
}

void CProcessPriority::OnShutdown()
{
	if(m_pDiscordPriorityThread)
	{
		thread_wait(m_pDiscordPriorityThread);
		m_pDiscordPriorityThread = nullptr;
	}
	m_DiscordPriorityThreadRunning.store(false);
}

void CProcessPriority::OnConsoleInit()
{
	Console()->Chain("fc_high_process_priority", ConchainDDNetProcessPriority, this);
	Console()->Chain("fc_discord_normal_process_priority", ConchainDiscordProcessPriority, this);
}

void CProcessPriority::ConchainDDNetProcessPriority(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	// OnRender applies the new value on the next frame
	(void)pResult;
	(void)pUserData;
}

void CProcessPriority::ConchainDiscordProcessPriority(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	(void)pResult;
	(void)pUserData;
}
