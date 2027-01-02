#ifndef ENGINE_CLIENT_CLIP_RECORDER_H
#define ENGINE_CLIENT_CLIP_RECORDER_H

#include <engine/graphics.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// Freedom: the last seconds of the game as a video with sound, always kept in memory (already compressed)
// and written to an mp4 file on request. Sound sources: the game itself, the other programs, the microphone.
class CClipRecorder : public IGraphics::IFrameSink
{
public:
	enum ESource
	{
		SOURCE_GAME = 0,
		SOURCE_DESKTOP,
		SOURCE_MIC,
		NUM_SOURCES,
	};
	class CSettings
	{
	public:
		int m_Width = 0; // of the video, even numbers
		int m_Height = 0;
		int m_Fps = 60;
		int m_Quality = 1; // 0 small .. 2 good
		bool m_Av1 = false; // instead of H.264 if the graphics card can do it
		int m_MaxRate = 0; // kbit/s
		int m_AudioRate = 128; // kbit/s
		bool m_aSources[NUM_SOURCES] = {false, false, false};
		std::string m_MicDevice; // empty: the default one
		bool operator==(const CSettings &Other) const = default;
	};
	enum class EResult
	{
		NONE,
		SAVED,
		FAILED,
	};

	static CClipRecorder &Get();
	static bool IsSupported();
	// kbit/s at most for the picture and for the sound
	static void Rates(int Height, int Fps, int Quality, int Length, int &MaxRate, int &AudioRate);
	// how big a file usually gets, in MB
	static float FileSize(const CSettings &Settings, int Seconds);
	static bool CanAv1(); // known once something was recorded

	// all of these on the main thread
	void Start(const CSettings &Settings);
	void Stop();
	void Shutdown(); // waits until everything is finished
	bool IsRunning() const { return m_pSession != nullptr; }
	bool HasFailed() const; // the video encoder doesn't work with these settings
	const CSettings &Settings() const { return m_Settings; }
	void SetLength(int Seconds);
	void SetVolume(ESource Source, float Volume);
	float Peak(ESource Source); // loudest value since the last call
	bool SourceWorks(ESource Source) const;
	int SecondsReady() const;
	bool IsFrameDue(int64_t Now);
	bool Save(const char *pCompletePath); // false: nothing to save or still busy with the last one
	EResult PollResult(int64_t &FileSize); // once per finished file

	// audio thread of the game
	static void TapGameSound(const short *pSamples, int Frames, int Rate);
	// graphics thread
	void OnFrame(const uint8_t *pRgba, int Width, int Height, size_t Stride, bool BottomUp, int64_t Time, const CInUse &pInUse) override;

	static std::vector<std::string> Microphones();

private:
	class CSession;
	std::shared_ptr<CSession> Session() const;

	mutable std::mutex m_SessionMutex; // for the threads that aren't the main thread
	std::shared_ptr<CSession> m_pSession;
	std::vector<std::shared_ptr<CSession>> m_vpFinishing; // they still close their devices or write a file
	CSettings m_Settings;
	int m_Length = 30;
	float m_aVolumes[NUM_SOURCES] = {1.0f, 1.0f, 1.0f};
	int64_t m_LastFrame = -1;
	void Reap(bool Wait);
};

#endif
