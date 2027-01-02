#ifndef ENGINE_CLIENT_CLIP_NVENC_H
#define ENGINE_CLIENT_CLIP_NVENC_H

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// Freedom: the video encoder that is part of the graphics cards of NVIDIA. It compresses the clips next to the game:
// that costs neither frames nor processor time, so it can take the slow settings that make small files.
class CClipNvenc
{
public:
	class CPacket
	{
	public:
		const uint8_t *m_pData = nullptr;
		size_t m_Size = 0;
		int64_t m_Pts = 0; // when it is shown
		int64_t m_Dts = 0; // when it is decoded, always rising
		bool m_Key = false;
	};
	using FPacket = std::function<void(const CPacket &Packet)>;

	CClipNvenc();
	~CClipNvenc();

	// Av1: instead of H.264. Quality: lower is better, up to 51. MaxRate: kbit/s.
	// False: there is no such card, or it is too old.
	bool Open(bool Av1, int Width, int Height, int Fps, float Quality, int MaxRate, FPacket &&OnPacket);
	const std::vector<uint8_t> &Header() const; // what a decoder has to know before the first picture
	// where the next picture belongs: NV12, the colors right below the brightness, nullptr: it doesn't work anymore
	uint8_t *NextPicture(int &Pitch);
	// the packets of a picture arrive a few pictures later
	bool Encode(int64_t Time, bool Key);
	// all packets that are still missing
	bool Flush();
	// whether the card has AV1 as well: known as soon as one of these was opened
	static bool CanAv1();

private:
	class CImpl;
	std::unique_ptr<CImpl> m_pImpl;
};

#endif
