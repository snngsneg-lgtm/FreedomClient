/* Copyright © 2026 BestProject Team */
#include "rollback_demo.h"

#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/demo.h>
#include <engine/map.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/components/broadcast.h>
#include <game/client/gameclient.h>

#include <algorithm>

static const char *RollbackText(const char *pRussian, const char *pEnglish)
{
	return str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? pRussian : pEnglish;
}

void CRollbackDemo::ConSaveRollback(IConsole::IResult *pResult, void *pUserData)
{
	(void)pResult;
	static_cast<CRollbackDemo *>(pUserData)->SaveRollback();
}

void CRollbackDemo::SaveRollback()
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		GameClient()->m_Broadcast.DoBroadcast(RollbackText("Роллбек работает только на сервере", "Rollback is only available while online"));
		return;
	}

	if(!g_Config.m_ClReplays)
	{
		GameClient()->m_Broadcast.DoBroadcast(RollbackText("Сначала включи запись роллбеков", "Enable rollback recording first"));
		return;
	}

	IDemoRecorder *pReplayRecorder = DemoRecorder(RECORDER_REPLAYS);
	if(!pReplayRecorder->IsRecording())
	{
		GameClient()->m_Broadcast.DoBroadcast(RollbackText("Запись ещё не началась, перезайди на сервер", "The recording has not started yet, rejoin the server"));
		return;
	}

	const int AvailableLength = pReplayRecorder->Length();
	if(AvailableLength < 1)
	{
		GameClient()->m_Broadcast.DoBroadcast(RollbackText("Подожди хотя бы секунду", "Wait at least 1 second before rollback"));
		return;
	}

	// save_replay writes into demos/replays/<name>.demo: the subfolder has to be there
	Storage()->CreateFolder("demos", IStorage::TYPE_SAVE);
	Storage()->CreateFolder("demos/replays", IStorage::TYPE_SAVE);
	Storage()->CreateFolder(FOLDER, IStorage::TYPE_SAVE);

	const int WantedLength = std::clamp(g_Config.m_ClReplayLength, 10, 300);
	const int Length = std::min(WantedLength, AvailableLength);

	char aTimestamp[20];
	str_timestamp(aTimestamp, sizeof(aTimestamp));

	char aFilename[IO_MAX_PATH_LENGTH];
	str_format(aFilename, sizeof(aFilename), "rollback/%s_%s_(rollback)", GameClient()->Map()->BaseName(), aTimestamp);

	char aCommand[IO_MAX_PATH_LENGTH + 64];
	str_format(aCommand, sizeof(aCommand), "save_replay %d \"%s\"", Length, aFilename);
	Console()->ExecuteLine(aCommand, IConsole::CLIENT_ID_UNSPECIFIED);

	char aMessage[128];
	str_format(aMessage, sizeof(aMessage), RollbackText("Роллбек сохранён: последние %d сек", "Rollback saved: the last %d s"), Length);
	GameClient()->m_Broadcast.DoBroadcast(aMessage);
}

void CRollbackDemo::OnConsoleInit()
{
	Console()->Register("fc_save_rollback", "", CFGFLAG_CLIENT, ConSaveRollback, this, "Save the last cl_replay_length seconds as a rollback demo (demos/replays/rollback)");
}
