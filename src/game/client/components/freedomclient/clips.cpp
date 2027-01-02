#include "clips.h"

#include <base/str.h>
#include <base/time.h>

#include <engine/map.h>
#include <engine/shared/config.h>
#include <engine/shared/video.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>

#include <algorithm>

static const char *ClipsText(const char *pRussian, const char *pEnglish)
{
	return str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? pRussian : pEnglish;
}

void CClips::OnConsoleInit()
{
	Console()->Register("fc_clip_save", "", CFGFLAG_CLIENT, ConSave, this, "Save the last fc_clips_length seconds as a video (folder clips)");
}

void CClips::ConSave(IConsole::IResult *pResult, void *pUserData)
{
	(void)pResult;
	static_cast<CClips *>(pUserData)->Save();
}

void CClips::OnShutdown()
{
	CClipRecorder::Get().Shutdown();
}

CClipRecorder::CSettings CClips::WantedSettings() const
{
	CClipRecorder::CSettings Settings;
	const int ScreenWidth = std::max(Graphics()->ScreenWidth(), 2);
	const int ScreenHeight = std::max(Graphics()->ScreenHeight(), 2);
	const int Height = std::min(g_Config.m_FcClipsHeight, ScreenHeight);
	Settings.m_Height = std::max(Height & ~1, 2);
	Settings.m_Width = std::max((int)((int64_t)Height * ScreenWidth / ScreenHeight) & ~1, 2);
	Settings.m_Fps = g_Config.m_FcClipsFps;
	Settings.m_Quality = g_Config.m_FcClipsQuality;
	Settings.m_Av1 = g_Config.m_FcClipsAv1;
	CClipRecorder::Rates(Settings.m_Height, Settings.m_Fps, Settings.m_Quality, g_Config.m_FcClipsLength, Settings.m_MaxRate, Settings.m_AudioRate);
	Settings.m_aSources[CClipRecorder::SOURCE_GAME] = g_Config.m_FcClipsGame;
	Settings.m_aSources[CClipRecorder::SOURCE_DESKTOP] = g_Config.m_FcClipsDesktop;
	Settings.m_aSources[CClipRecorder::SOURCE_MIC] = g_Config.m_FcClipsMic;
	Settings.m_MicDevice = g_Config.m_FcClipsMicDevice;
	return Settings;
}

void CClips::Save()
{
	if(!CClipRecorder::IsSupported())
		return;
	if(!g_Config.m_FcClips)
	{
		GameClient()->m_Broadcast.DoBroadcast(ClipsText("Сначала включи запись клипов", "Enable the clips first"));
		return;
	}
	Storage()->CreateFolder(FOLDER, IStorage::TYPE_SAVE);
	char aTimestamp[20];
	str_timestamp(aTimestamp, sizeof(aTimestamp));
	const char *pMap = GameClient()->Map()->IsLoaded() ? GameClient()->Map()->BaseName() : "menu";
	char aName[128];
	str_copy(aName, pMap);
	str_sanitize_filename(aName);
	char aFilename[IO_MAX_PATH_LENGTH];
	str_format(aFilename, sizeof(aFilename), "%s/%s_%s.mp4", FOLDER, aName, aTimestamp);
	char aPath[IO_MAX_PATH_LENGTH];
	Storage()->GetCompletePath(IStorage::TYPE_SAVE, aFilename, aPath, sizeof(aPath));
	if(!CClipRecorder::Get().Save(aPath))
		GameClient()->m_Broadcast.DoBroadcast(ClipsText("Подожди секунду и попробуй ещё раз", "Wait a second and try again"));
}

void CClips::OnRender()
{
	if(!CClipRecorder::IsSupported())
		return;
	CClipRecorder &Recorder = CClipRecorder::Get();

	int64_t FileSize = 0;
	const CClipRecorder::EResult Result = Recorder.PollResult(FileSize);
	if(Result != CClipRecorder::EResult::NONE)
	{
		char aMessage[128];
		if(Result == CClipRecorder::EResult::SAVED)
			str_format(aMessage, sizeof(aMessage), ClipsText("Клип сохранён: %.1f МБ", "Clip saved: %.1f MB"), FileSize / 1000000.0f);
		else
			str_copy(aMessage, ClipsText("Не получилось сохранить клип", "Could not save the clip"));
		GameClient()->m_Broadcast.DoBroadcast(aMessage);
	}

	bool Record = g_Config.m_FcClips;
#if defined(CONF_VIDEORECORDER)
	if(IVideo::Current())
		Record = false;
#endif
	if(!Record)
	{
		if(Recorder.IsRunning())
			Recorder.Stop();
		return;
	}

	const int64_t Now = time_get();
	Recorder.SetLength(g_Config.m_FcClipsLength);
	Recorder.SetVolume(CClipRecorder::SOURCE_GAME, g_Config.m_FcClipsGameVolume / 100.0f);
	Recorder.SetVolume(CClipRecorder::SOURCE_DESKTOP, g_Config.m_FcClipsDesktopVolume / 100.0f);
	Recorder.SetVolume(CClipRecorder::SOURCE_MIC, g_Config.m_FcClipsMicVolume / 100.0f);

	const CClipRecorder::CSettings Wanted = WantedSettings();
	if(!(Wanted == m_Wanted))
	{
		m_Wanted = Wanted;
		m_WantedSince = Now;
	}
	// what is recorded already gets lost with new settings: only once they stay the same for a moment
	if(!Recorder.IsRunning() || (!(Recorder.Settings() == Wanted) && Now - m_WantedSince > time_freq()))
		Recorder.Start(Wanted);

	if(Recorder.IsFrameDue(Now))
		Graphics()->ReadFrame(&Recorder, Recorder.Settings().m_Width, Recorder.Settings().m_Height, Now);
}
