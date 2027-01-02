#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_CLIPS_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_CLIPS_H

#include <engine/client/clip_recorder.h>
#include <engine/console.h>

#include <game/client/component.h>

// Freedom: clips like in Medal. The last seconds with sound are always there, fc_clip_save writes them to an mp4 file.
class CClips : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnRender() override;
	void OnShutdown() override;

	void Save();
	CClipRecorder::CSettings WantedSettings() const;
	bool IsRecording() const { return CClipRecorder::Get().IsRunning(); }

	static constexpr const char *FOLDER = "clips";

private:
	CClipRecorder::CSettings m_Wanted;
	int64_t m_WantedSince = 0;

	static void ConSave(IConsole::IResult *pResult, void *pUserData);
};

#endif
