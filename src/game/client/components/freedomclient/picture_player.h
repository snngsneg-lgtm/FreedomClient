#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_PICTURE_PLAYER_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_PICTURE_PLAYER_H

#include <engine/graphics.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

class IStorage;

// Freedom: opens a picture or an animation in a thread of its own and hands over its pictures one after the other, made
// bigger for the screen without becoming blurry. Only a few are kept in memory, so that they can have their full size.
class CPicturePlayer
{
public:
	class CFrame
	{
	public:
		CImageInfo m_Image;
		int m_DurationMs = 0;
		bool m_Last = false; // the animation is over, the first one follows
		CFrame() = default;
		CFrame(CFrame &&Other) = default;
		CFrame &operator=(CFrame &&Other) = default;
		~CFrame() { m_Image.Free(); }
	};

	CPicturePlayer(IGraphics *pGraphics, IStorage *pStorage, const char *pPath, int ScreenWidth, int ScreenHeight);
	~CPicturePlayer();

	std::optional<CFrame> Next(); // nothing: not ready yet
	bool Failed() const { return m_Failed; }
	// known as soon as there is a picture
	int Width() const { return m_Width; } // as it is in the file
	int Height() const { return m_Height; }
	bool KeepAll() const { return m_KeepAll; } // few enough to keep all of them on the graphics card: every one comes only once

private:
	static constexpr size_t MAX_READY = 3;
	static constexpr size_t MAX_KEPT_BYTES = 256ull * 1024ull * 1024ull;

	IGraphics *m_pGraphics;
	IStorage *m_pStorage;
	const std::string m_Path;
	const int m_ScreenWidth;
	const int m_ScreenHeight;
	std::atomic<bool> m_Failed{false};
	std::atomic<int> m_Width{0};
	std::atomic<int> m_Height{0};
	std::atomic<bool> m_KeepAll{false};

	std::mutex m_Mutex;
	std::condition_variable m_Cond;
	std::deque<CFrame> m_ReadyFrames;
	bool m_Stop = false;
	std::thread m_Thread;

	void Run();
};

#endif
