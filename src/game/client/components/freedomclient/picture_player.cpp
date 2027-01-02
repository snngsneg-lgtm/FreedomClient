#include "picture_player.h"

#include "picture_upscale.h"
#include "picture_wic.h"

#include <base/detect.h>
#include <base/log.h>

#include <engine/storage.h>

#include <game/client/components/bestclient/media_decoder.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#if defined(CONF_FAMILY_WINDOWS)
#include <windows.h>
#endif

namespace
{
// what the decoder of the client can open on its own
class CDecodedPictures : public IPictureReader
{
	SMediaDecodedFrames m_Frames;
	size_t m_Next = 0;

public:
	~CDecodedPictures() override { m_Frames.Free(); }
	bool Open(IGraphics *pGraphics, const char *pPath, const void *pData, size_t Size, int MaxDimension)
	{
		const unsigned char *pBytes = static_cast<const unsigned char *>(pData);
		SMediaDecodeLimits Limits;
		Limits.m_MaxDimension = 1280;
		Limits.m_MaxTotalBytes = 192ull * 1024ull * 1024ull;
		if(!MediaDecoder::IsLikelyAnimatedImageExtension(MediaDecoder::ExtractExtensionLower(pPath)) ||
			!MediaDecoder::DecodeAnimatedImageCpu(pGraphics, pBytes, Size, pPath, m_Frames, Limits) || m_Frames.Empty())
		{
			m_Frames.Free();
			if(!MediaDecoder::DecodeStaticImageCpu(pGraphics, pBytes, Size, pPath, m_Frames, MaxDimension) || m_Frames.Empty())
				return false;
		}
		m_Width = m_Frames.m_Width;
		m_Height = m_Frames.m_Height;
		m_NumFrames = (int)m_Frames.m_vFrames.size();
		return m_Frames.m_vFrames.front().m_Image.m_Format == CImageInfo::FORMAT_RGBA;
	}
	bool Next(std::vector<uint8_t> &vPixels, int &DurationMs) override
	{
		if(m_Next >= m_Frames.m_vFrames.size())
			return false;
		const SMediaRawFrame &Frame = m_Frames.m_vFrames[m_Next++];
		vPixels.assign(Frame.m_Image.m_pData, Frame.m_Image.m_pData + (size_t)m_Width * m_Height * 4);
		DurationMs = std::max(Frame.m_DurationMs, 10);
		return true;
	}
	void Rewind() override { m_Next = 0; }
};
}

CPicturePlayer::CPicturePlayer(IGraphics *pGraphics, IStorage *pStorage, const char *pPath, int ScreenWidth, int ScreenHeight) :
	m_pGraphics(pGraphics), m_pStorage(pStorage), m_Path(pPath), m_ScreenWidth(ScreenWidth), m_ScreenHeight(ScreenHeight)
{
	m_Thread = std::thread([this] { Run(); });
}

CPicturePlayer::~CPicturePlayer()
{
	{
		const std::unique_lock Lock(m_Mutex);
		m_Stop = true;
	}
	m_Cond.notify_all();
	m_Thread.join();
}

std::optional<CPicturePlayer::CFrame> CPicturePlayer::Next()
{
	const std::unique_lock Lock(m_Mutex);
	if(m_ReadyFrames.empty())
		return std::nullopt;
	std::optional<CFrame> Frame(std::move(m_ReadyFrames.front()));
	m_ReadyFrames.pop_front();
	m_Cond.notify_all();
	return Frame;
}

void CPicturePlayer::Run()
{
#if defined(CONF_FAMILY_WINDOWS)
	// the game is more important
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
	constexpr int MaxDimension = 3840;
	void *pData = nullptr;
	unsigned Size = 0;
	if(!m_pStorage->ReadFile(m_Path.c_str(), IStorage::TYPE_SAVE, &pData, &Size))
	{
		m_Failed = true;
		return;
	}
	{
		std::unique_ptr<IPictureReader> pReader = OpenPictureWic(pData, Size, MaxDimension);
		if(!pReader)
		{
			auto pDecoded = std::make_unique<CDecodedPictures>();
			if(pDecoded->Open(m_pGraphics, m_Path.c_str(), pData, Size, MaxDimension))
				pReader = std::move(pDecoded);
		}
		if(pReader)
		{
			const int Width = pReader->m_Width, Height = pReader->m_Height, NumFrames = pReader->m_NumFrames;
			const float Scale = CPictureUpscaler::Scale(Width, Height, m_ScreenWidth, m_ScreenHeight);
			const int OutWidth = std::max((int)(Width * Scale + 0.5f), 1), OutHeight = std::max((int)(Height * Scale + 0.5f), 1);
			const size_t OutSize = (size_t)OutWidth * OutHeight * 4, Line = (size_t)Width * 4;
			m_Width = Width;
			m_Height = Height;
			m_KeepAll = NumFrames == 1 || OutSize * NumFrames <= MAX_KEPT_BYTES;

			CPictureUpscaler Upscaler;
			std::vector<uint8_t> vPixels, vLast, vOut(OutSize);
			while(true)
			{
				int NumRead = 0, DurationMs = 0;
				bool More = pReader->Next(vPixels, DurationMs);
				while(More)
				{
					++NumRead;
					// often only a part of the picture moves
					int From = 0, To = Height;
					if(vLast.size() == vPixels.size())
					{
						while(From < To && std::memcmp(&vLast[Line * From], &vPixels[Line * From], Line) == 0)
							++From;
						while(To > From && std::memcmp(&vLast[Line * (To - 1)], &vPixels[Line * (To - 1)], Line) == 0)
							--To;
					}
					Upscaler.Run(vPixels.data(), Width, Height, vOut.data(), OutWidth, OutHeight, NumFrames > 1, From, To);
					std::swap(vLast, vPixels);

					CFrame Frame;
					Frame.m_DurationMs = DurationMs;
					Frame.m_Image.m_Width = OutWidth;
					Frame.m_Image.m_Height = OutHeight;
					Frame.m_Image.m_Format = CImageInfo::FORMAT_RGBA;
					Frame.m_Image.m_pData = static_cast<uint8_t *>(malloc(OutSize));
					if(!Frame.m_Image.m_pData)
						break;
					std::memcpy(Frame.m_Image.m_pData, vOut.data(), OutSize);
					More = pReader->Next(vPixels, DurationMs);
					Frame.m_Last = !More;

					std::unique_lock Lock(m_Mutex);
					m_Cond.wait(Lock, [&] { return m_Stop || m_ReadyFrames.size() < MAX_READY; });
					if(m_Stop)
						break;
					m_ReadyFrames.push_back(std::move(Frame));
				}
				const std::unique_lock Lock(m_Mutex);
				if(NumRead == 0)
					m_Failed = true;
				if(m_Stop || m_Failed || More || m_KeepAll)
					break;
				pReader->Rewind();
			}
		}
		else
			m_Failed = true;
	}
	free(pData);
	if(m_Failed)
		log_error("backdrop", "Could not open the picture '%s'", m_Path.c_str());
}
