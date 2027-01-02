#include "clip_recorder.h"

#include "clip_nvenc.h"

#include <base/detect.h>
#include <base/log.h>
#include <base/str.h>
#include <base/time.h>

#include <algorithm>

// how much data a video needs compared to 720p with 60 pictures per second (bigger ones compress better)
static float VideoAmount(int Height, int Fps)
{
	const float Size = Height / 720.0f;
	const float Pixels = Size > 1.0f ? Size * std::max(1.0f, Size * 0.85f) : std::max(0.3f, Size * Size);
	return Pixels * (0.4f + 0.6f * Fps / 60.0f);
}

void CClipRecorder::Rates(int Height, int Fps, int Quality, int Length, int &MaxRate, int &AudioRate)
{
	const float aBase[] = {2400.0f, 4500.0f, 9000.0f};
	const int aAudio[] = {96, 128, 160};
	Quality = std::clamp(Quality, 0, 2);
	AudioRate = aAudio[Quality];
	MaxRate = (int)(aBase[Quality] * VideoAmount(Height, Fps));
	if(Quality == 0)
	{
		// the whole file fits into 10 MB as long as the length allows it: that much can be sent in Discord for free
		const int Fits = (int)(9.0f * 8000.0f / (std::max(Length, 1) + 2.0f)) - AudioRate;
		MaxRate = std::clamp(Fits, std::min(700, MaxRate), MaxRate);
	}
}

float CClipRecorder::FileSize(const CSettings &Settings, int Seconds)
{
	static const float s_aaUsual[2][3] = {{1000.0f, 1500.0f, 2300.0f}, {750.0f, 1100.0f, 1600.0f}};
	const float Usual = s_aaUsual[Settings.m_Av1 && CanAv1()][std::clamp(Settings.m_Quality, 0, 2)] * VideoAmount(Settings.m_Height, Settings.m_Fps);
	return (std::min(Usual, Settings.m_MaxRate * 0.9f) + Settings.m_AudioRate) * (Seconds + 1) / 8000.0f;
}

bool CClipRecorder::CanAv1()
{
	return CClipNvenc::CanAv1();
}

#if defined(CONF_VIDEORECORDER)

#include <SDL.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
};

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <thread>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define CLIPS_SSE2
#endif

#if defined(CONF_FAMILY_WINDOWS)
#if !defined(NOBITMAP)
#define NOBITMAP // mmreg.h without wingdi.h
#endif
#include <windows.h>
//
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#if !defined(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK)
// the headers only have these for Windows 10 and newer, older versions just fail to activate it
#define VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK L"VAD\\Process_Loopback"
enum PROCESS_LOOPBACK_MODE
{
	PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE = 0,
	PROCESS_LOOPBACK_MODE_EXCLUDE_TARGET_PROCESS_TREE = 1,
};
struct AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS
{
	DWORD TargetProcessId;
	PROCESS_LOOPBACK_MODE ProcessLoopbackMode;
};
enum AUDIOCLIENT_ACTIVATION_TYPE
{
	AUDIOCLIENT_ACTIVATION_TYPE_DEFAULT = 0,
	AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK = 1,
};
struct AUDIOCLIENT_ACTIVATION_PARAMS
{
	AUDIOCLIENT_ACTIVATION_TYPE ActivationType;
	union
	{
		AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS ProcessLoopbackParams;
	};
};
#endif
#endif

using namespace std::chrono_literals;

static constexpr int SOUND_RATE = 48000;
// the sound is put together this much later, until then all sources have delivered theirs
static constexpr int SOUND_DELAY = SOUND_RATE / 4;
static std::atomic<bool> gs_TapGame{false};
// it stopped working once: not again until the next start
static std::atomic<bool> gs_NvencBroken{false};

static void LowerThreadPriority()
{
#if defined(CONF_FAMILY_WINDOWS)
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
}

static void LogAvError(const char *pWhat, int Error)
{
	char aError[AV_ERROR_MAX_STRING_SIZE];
	av_strerror(Error, aError, sizeof(aError));
	log_error("clips", "%s: %s", pWhat, aError);
}

// RGB to what the encoders take: the brightness of every pixel and one color for four of them (NV12, BT.709). Players
// expect the color at the left one of two pixels, so it is made of three with the weights 1 2 1. Always two rows at once.
class CColorConverter
{
	static constexpr int PAD = 16;
	std::vector<int16_t> m_vU, m_vV; // of the columns of two rows, times 32
	const int m_Width;

	// brightness of the pixels From to m_Width, colors of the columns
	void Columns(const uint8_t *pRow0, const uint8_t *pRow1, uint8_t *pY0, uint8_t *pY1, int From)
	{
		const auto Brightness = [](const uint8_t *pPixel) { return (uint8_t)((5983 * pPixel[0] + 20127 * pPixel[1] + 2032 * pPixel[2] + (16 << 15) + (1 << 14)) >> 15); };
		int16_t *pU = m_vU.data() + PAD, *pV = m_vV.data() + PAD;
		for(int x = From; x < m_Width; ++x)
		{
			const uint8_t *pPixel0 = pRow0 + (size_t)x * 4, *pPixel1 = pRow1 + (size_t)x * 4;
			pY0[x] = Brightness(pPixel0);
			pY1[x] = Brightness(pPixel1);
			const int Red = pPixel0[0] + pPixel1[0], Green = pPixel0[1] + pPixel1[1], Blue = pPixel0[2] + pPixel1[2];
			pU[x] = (int16_t)((-3298 * Red - 11094 * Green + 14392 * Blue) >> 11);
			pV[x] = (int16_t)((14392 * Red - 13072 * Green - 1320 * Blue) >> 11);
		}
	}

	void Colors(uint8_t *pUv, int From) const
	{
		const int16_t *pU = m_vU.data() + PAD, *pV = m_vV.data() + PAD;
		for(int x = From; x < m_Width; x += 2)
		{
			pUv[x] = (uint8_t)((pU[x - 1] + 2 * pU[x] + pU[x + 1] + (128 << 7) + (1 << 6)) >> 7);
			pUv[x + 1] = (uint8_t)((pV[x - 1] + 2 * pV[x] + pV[x + 1] + (128 << 7) + (1 << 6)) >> 7);
		}
	}

#if defined(CLIPS_SSE2)
	int ColumnsFast(const uint8_t *pRow0, const uint8_t *pRow1, uint8_t *pY0, uint8_t *pY1)
	{
		const auto Pair = [](int First, int Second) { return _mm_set1_epi32((int)((uint32_t)(uint16_t)First | ((uint32_t)(uint16_t)Second << 16))); };
		const __m128i Bytes = _mm_set1_epi32(0x00FF00FF);
		const __m128i YRedBlue = Pair(5983, 2032), YGreen = Pair(20127, 0), YAdd = _mm_set1_epi32((16 << 15) + (1 << 14));
		const __m128i URedBlue = Pair(-3298, 14392), UGreen = Pair(-11094, 0);
		const __m128i VRedBlue = Pair(14392, -1320), VGreen = Pair(-13072, 0);
		int16_t *pU = m_vU.data() + PAD, *pV = m_vV.data() + PAD;
		int x = 0;
		for(; x + 8 <= m_Width; x += 8)
		{
			__m128i aaY[2][2], aU[2], aV[2];
			for(int i = 0; i < 2; ++i)
			{
				const __m128i Pixels0 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(pRow0 + ((size_t)x + i * 4) * 4));
				const __m128i Pixels1 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(pRow1 + ((size_t)x + i * 4) * 4));
				const __m128i RedBlue0 = _mm_and_si128(Pixels0, Bytes), RedBlue1 = _mm_and_si128(Pixels1, Bytes);
				const __m128i Green0 = _mm_srli_epi16(Pixels0, 8), Green1 = _mm_srli_epi16(Pixels1, 8);
				const auto Mix = [](__m128i RedBlue, __m128i Green, __m128i FactorsRedBlue, __m128i FactorsGreen) {
					return _mm_add_epi32(_mm_madd_epi16(RedBlue, FactorsRedBlue), _mm_madd_epi16(Green, FactorsGreen));
				};
				aaY[0][i] = _mm_srai_epi32(_mm_add_epi32(Mix(RedBlue0, Green0, YRedBlue, YGreen), YAdd), 15);
				aaY[1][i] = _mm_srai_epi32(_mm_add_epi32(Mix(RedBlue1, Green1, YRedBlue, YGreen), YAdd), 15);
				const __m128i RedBlue = _mm_add_epi16(RedBlue0, RedBlue1), Green = _mm_add_epi16(Green0, Green1);
				aU[i] = _mm_srai_epi32(Mix(RedBlue, Green, URedBlue, UGreen), 11);
				aV[i] = _mm_srai_epi32(Mix(RedBlue, Green, VRedBlue, VGreen), 11);
			}
			const __m128i Y0 = _mm_packs_epi32(aaY[0][0], aaY[0][1]), Y1 = _mm_packs_epi32(aaY[1][0], aaY[1][1]);
			_mm_storel_epi64(reinterpret_cast<__m128i *>(pY0 + x), _mm_packus_epi16(Y0, Y0));
			_mm_storel_epi64(reinterpret_cast<__m128i *>(pY1 + x), _mm_packus_epi16(Y1, Y1));
			_mm_storeu_si128(reinterpret_cast<__m128i *>(pU + x), _mm_packs_epi32(aU[0], aU[1]));
			_mm_storeu_si128(reinterpret_cast<__m128i *>(pV + x), _mm_packs_epi32(aV[0], aV[1]));
		}
		return x;
	}

	int ColorsFast(uint8_t *pUv) const
	{
		const int16_t *pU = m_vU.data() + PAD, *pV = m_vV.data() + PAD;
		const __m128i Add = _mm_set1_epi16((128 << 7) + (1 << 6)), Even = _mm_set1_epi32(0x0000FFFF);
		const auto Smooth = [&](const int16_t *pIn) {
			const __m128i Left = _mm_loadu_si128(reinterpret_cast<const __m128i *>(pIn - 1));
			const __m128i Middle = _mm_loadu_si128(reinterpret_cast<const __m128i *>(pIn));
			const __m128i Right = _mm_loadu_si128(reinterpret_cast<const __m128i *>(pIn + 1));
			return _mm_srai_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(Left, Right), _mm_slli_epi16(Middle, 1)), Add), 7);
		};
		const auto Both = [&](int x) { return _mm_or_si128(_mm_and_si128(Smooth(pU + x), Even), _mm_slli_epi32(Smooth(pV + x), 16)); };
		int x = 0;
		for(; x + 16 <= m_Width; x += 16)
			_mm_storeu_si128(reinterpret_cast<__m128i *>(pUv + x), _mm_packus_epi16(Both(x), Both(x + 8)));
		return x;
	}
#endif

public:
	explicit CColorConverter(int Width) :
		m_vU(Width + PAD * 2, 0), m_vV(Width + PAD * 2, 0), m_Width(Width) {}

	void Convert(const uint8_t *pRgba, ptrdiff_t Stride, int Height, uint8_t *pY, ptrdiff_t StrideY, uint8_t *pUv, ptrdiff_t StrideUv)
	{
		for(int y = 0; y + 1 < Height; y += 2)
		{
			const uint8_t *pRow0 = pRgba + Stride * y, *pRow1 = pRow0 + Stride;
			uint8_t *pY0 = pY + StrideY * y, *pY1 = pY0 + StrideY;
			int From = 0;
#if defined(CLIPS_SSE2)
			From = ColumnsFast(pRow0, pRow1, pY0, pY1);
#endif
			Columns(pRow0, pRow1, pY0, pY1, From);
			m_vU[PAD - 1] = m_vU[PAD];
			m_vV[PAD - 1] = m_vV[PAD];
			uint8_t *pRowUv = pUv + StrideUv * (y / 2);
			From = 0;
#if defined(CLIPS_SSE2)
			From = ColorsFast(pRowUv);
#endif
			Colors(pRowUv, From);
		}
	}
};

#if defined(CONF_FAMILY_WINDOWS)
// The sound of all programs but this one. Before Windows 10 2004 that isn't possible: then everything that is
// heard is recorded, and the sound of the game must not be added again.
class CLoopbackCapture
{
	using CActivateBase = Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, Microsoft::WRL::FtmBase, IActivateAudioInterfaceCompletionHandler>;
	class CActivateHandler : public CActivateBase
	{
	public:
		HANDLE m_Done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		~CActivateHandler() override { CloseHandle(m_Done); }
		STDMETHOD(ActivateCompleted)
		(IActivateAudioInterfaceAsyncOperation *pOperation) override
		{
			(void)pOperation;
			SetEvent(m_Done);
			return S_OK;
		}
	};

	Microsoft::WRL::ComPtr<IAudioClient> m_pClient;
	Microsoft::WRL::ComPtr<IAudioCaptureClient> m_pCapture;
	bool m_WithGame = false;

	bool ActivateWithoutGame()
	{
		AUDIOCLIENT_ACTIVATION_PARAMS Params{};
		Params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
		Params.ProcessLoopbackParams.TargetProcessId = GetCurrentProcessId();
		Params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_EXCLUDE_TARGET_PROCESS_TREE;
		PROPVARIANT Variant{};
		Variant.vt = VT_BLOB;
		Variant.blob.cbSize = sizeof(Params);
		Variant.blob.pBlobData = reinterpret_cast<BYTE *>(&Params);
		auto pHandler = Microsoft::WRL::Make<CActivateHandler>();
		Microsoft::WRL::ComPtr<IActivateAudioInterfaceAsyncOperation> pOperation;
		if(!pHandler || FAILED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &Variant, pHandler.Get(), &pOperation)))
			return false;
		if(WaitForSingleObject(pHandler->m_Done, 3000) != WAIT_OBJECT_0)
			return false;
		HRESULT Result = E_FAIL;
		Microsoft::WRL::ComPtr<IUnknown> pUnknown;
		if(FAILED(pOperation->GetActivateResult(&Result, &pUnknown)) || FAILED(Result) || !pUnknown)
			return false;
		return SUCCEEDED(pUnknown.As(&m_pClient));
	}

	bool ActivateDevice()
	{
		Microsoft::WRL::ComPtr<IMMDeviceEnumerator> pEnumerator;
		Microsoft::WRL::ComPtr<IMMDevice> pDevice;
		if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&pEnumerator))))
			return false;
		if(FAILED(pEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &pDevice)))
			return false;
		return SUCCEEDED(pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(m_pClient.GetAddressOf())));
	}

	bool Begin()
	{
		WAVEFORMATEX Format{};
		Format.wFormatTag = WAVE_FORMAT_PCM;
		Format.nChannels = 2;
		Format.nSamplesPerSec = SOUND_RATE;
		Format.wBitsPerSample = 16;
		Format.nBlockAlign = 4;
		Format.nAvgBytesPerSec = SOUND_RATE * 4;
		const DWORD Flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
		constexpr REFERENCE_TIME Buffer = 2000000; // 200 ms
		return SUCCEEDED(m_pClient->Initialize(AUDCLNT_SHAREMODE_SHARED, Flags, Buffer, 0, &Format, nullptr)) &&
		       SUCCEEDED(m_pClient->GetService(IID_PPV_ARGS(&m_pCapture))) &&
		       SUCCEEDED(m_pClient->Start());
	}

public:
	bool Open()
	{
		m_WithGame = false;
		if(ActivateWithoutGame() && Begin())
			return true;
		Close();
		m_WithGame = true;
		if(ActivateDevice() && Begin())
			return true;
		Close();
		return false;
	}
	void Close()
	{
		if(m_pClient)
			m_pClient->Stop();
		m_pCapture.Reset();
		m_pClient.Reset();
		m_WithGame = false;
	}
	bool IsOpen() const { return m_pCapture != nullptr; }
	bool WithGame() const { return m_WithGame; }

	// false: the device is gone
	template<typename F>
	bool Read(F &&Deliver)
	{
		UINT32 Frames = 0;
		HRESULT Result = m_pCapture->GetNextPacketSize(&Frames);
		while(SUCCEEDED(Result) && Frames > 0)
		{
			BYTE *pData = nullptr;
			DWORD Flags = 0;
			Result = m_pCapture->GetBuffer(&pData, &Frames, &Flags, nullptr, nullptr);
			if(FAILED(Result) || Result == AUDCLNT_S_BUFFER_EMPTY)
				break;
			if(!(Flags & AUDCLNT_BUFFERFLAGS_SILENT))
				Deliver(reinterpret_cast<const short *>(pData), (int)Frames);
			m_pCapture->ReleaseBuffer(Frames);
			Result = m_pCapture->GetNextPacketSize(&Frames);
		}
		return SUCCEEDED(Result);
	}
};
#endif

// The sound of one source by its place on the time line. Where nothing came in there is silence.
class CSoundTrack
{
	static constexpr int CAPACITY = SOUND_RATE * 3;
	static constexpr int MAX_DRIFT = SOUND_RATE / 12;
	std::mutex m_Mutex;
	std::vector<float> m_vRing;
	int64_t m_End = -1; // place after the last frame
	SwrContext *m_pResampler = nullptr;
	int m_ResamplerRate = 0;
	std::vector<float> m_vConverted;

	void PushConverted(const float *pSamples, int Frames, int64_t End)
	{
		if(m_vRing.empty())
			m_vRing.resize(CAPACITY * 2, 0.0f);
		const int64_t Begin = std::max<int64_t>(End - Frames, 0);
		if(m_End < 0 || Begin < m_End - MAX_DRIFT)
			m_End = Begin;
		else if(Begin > m_End + MAX_DRIFT)
		{
			for(int64_t i = std::max(m_End, Begin - CAPACITY); i < Begin; ++i)
				m_vRing[(i % CAPACITY) * 2] = m_vRing[(i % CAPACITY) * 2 + 1] = 0.0f;
			m_End = Begin;
		}
		for(int i = 0; i < Frames; ++i, ++m_End)
		{
			const int64_t Place = (m_End % CAPACITY) * 2;
			m_vRing[Place] = pSamples[i * 2];
			m_vRing[Place + 1] = pSamples[i * 2 + 1];
		}
	}

public:
	std::atomic<float> m_Volume{1.0f};
	std::atomic<float> m_Peak{0.0f};
	std::atomic<bool> m_Works{false};

	~CSoundTrack() { swr_free(&m_pResampler); }

	// stereo, End: place on the time line after the last frame
	void Push(const void *pSamples, AVSampleFormat Format, int Frames, int Rate, int64_t End)
	{
		if(Frames <= 0)
			return;
		const std::unique_lock Lock(m_Mutex);
		m_Works = true;
		if(!m_pResampler || m_ResamplerRate != Rate)
		{
			swr_free(&m_pResampler);
			AVChannelLayout Stereo = AV_CHANNEL_LAYOUT_STEREO;
			if(swr_alloc_set_opts2(&m_pResampler, &Stereo, AV_SAMPLE_FMT_FLT, SOUND_RATE, &Stereo, Format, Rate, 0, nullptr) < 0 || swr_init(m_pResampler) < 0)
			{
				swr_free(&m_pResampler);
				return;
			}
			m_ResamplerRate = Rate;
		}
		const int MaxFrames = swr_get_out_samples(m_pResampler, Frames);
		if(MaxFrames <= 0)
			return;
		m_vConverted.resize((size_t)MaxFrames * 2);
		uint8_t *pOut = reinterpret_cast<uint8_t *>(m_vConverted.data());
		const uint8_t *pIn = static_cast<const uint8_t *>(pSamples);
		const int Converted = swr_convert(m_pResampler, &pOut, MaxFrames, &pIn, Frames);
		if(Converted > 0)
			PushConverted(m_vConverted.data(), std::min(Converted, CAPACITY), End);
	}

	void AddTo(float *pOut, int64_t Begin, int Frames)
	{
		const float Volume = m_Volume;
		float Loudest = 0.0f;
		{
			const std::unique_lock Lock(m_Mutex);
			if(m_End < 0)
				return;
			for(int i = 0; i < Frames; ++i)
			{
				const int64_t Place = Begin + i;
				if(Place >= m_End || Place < m_End - CAPACITY)
					continue;
				for(int c = 0; c < 2; ++c)
				{
					const float Value = m_vRing[(Place % CAPACITY) * 2 + c] * Volume;
					pOut[i * 2 + c] += Value;
					Loudest = std::max(Loudest, std::abs(Value));
				}
			}
		}
		if(Loudest > m_Peak)
			m_Peak = Loudest;
	}
};

class CClipRecorder::CSession : public std::enable_shared_from_this<CSession>
{
	class CPacketDeleter
	{
	public:
		void operator()(AVPacket *pPacket) const { av_packet_free(&pPacket); }
	};
	using CPacket = std::unique_ptr<AVPacket, CPacketDeleter>;

	class CPicture
	{
	public:
		const uint8_t *m_pData = nullptr;
		size_t m_Stride = 0;
		std::vector<uint8_t> m_vCopy; // only if it couldn't stay where the graphics put it
		IGraphics::IFrameSink::CInUse m_pInUse;
		bool m_BottomUp = false;
		int64_t m_Index = 0;

		~CPicture() { Release(); }
		void Release()
		{
			if(m_pInUse)
				*m_pInUse = false;
			m_pInUse = nullptr;
		}
	};

	const CSettings m_Settings;
	const int64_t m_StartTime = time_get_impl();
	std::atomic<bool> m_Stop{false};
	std::atomic<int> m_RunningThreads{0};
	std::vector<std::thread> m_vThreads;

	static constexpr int KEY_SECONDS = 2;

	// pictures on their way to the encoder
	static constexpr size_t MAX_WAITING = 5;
	std::mutex m_PictureMutex;
	std::condition_variable m_PictureCond;
	std::deque<std::unique_ptr<CPicture>> m_vpPictures;
	std::vector<std::unique_ptr<CPicture>> m_vpFreePictures;

	// the compressed last seconds
	std::mutex m_PacketMutex;
	std::condition_variable m_PacketCond;
	std::deque<CPacket> m_vpVideo;
	std::deque<CPacket> m_vpAudio;
	AVCodecParameters *m_pVideoParameters = nullptr;
	AVCodecParameters *m_pAudioParameters = nullptr;

	std::atomic<bool> m_Saving{false};
	int m_NumPictures = 0;
	int m_NumLeftOut = 0;

	double VideoTime(int64_t Index) const { return Index / (double)m_Settings.m_Fps; }
	bool HasSound() const { return m_Settings.m_aSources[SOURCE_GAME] || m_Settings.m_aSources[SOURCE_DESKTOP] || m_Settings.m_aSources[SOURCE_MIC]; }
	int64_t SoundPlace(int64_t Time) const { return (int64_t)((Time - m_StartTime) / (double)time_freq() * SOUND_RATE); }

	void StorePacket(CPacket pPacket, bool Video)
	{
		const std::unique_lock Lock(m_PacketMutex);
		if(Video)
		{
			m_vpVideo.push_back(std::move(pPacket));
			DropOld();
		}
		// without pictures (minimized) there is no need for more sound either
		else if(!m_vpVideo.empty() && pPacket->pts / (double)SOUND_RATE < VideoTime(m_vpVideo.back()->pts) + 5.0)
			m_vpAudio.push_back(std::move(pPacket));
		m_PacketCond.notify_all();
	}

	void StorePackets(AVCodecContext *pContext, bool Video)
	{
		while(true)
		{
			CPacket pPacket(av_packet_alloc());
			if(!pPacket || avcodec_receive_packet(pContext, pPacket.get()) < 0)
				return;
			StorePacket(std::move(pPacket), Video);
		}
	}

	// keeps the wanted seconds, from a key frame on
	void DropOld()
	{
		const double Begin = VideoTime(m_vpVideo.back()->pts) - m_Length;
		size_t NumDrop = 0;
		for(size_t i = 1; i < m_vpVideo.size() && VideoTime(m_vpVideo[i]->pts) <= Begin; ++i)
		{
			if(m_vpVideo[i]->flags & AV_PKT_FLAG_KEY)
				NumDrop = i;
		}
		m_vpVideo.erase(m_vpVideo.begin(), m_vpVideo.begin() + NumDrop);
		const double First = VideoTime(m_vpVideo.front()->pts);
		while(!m_vpAudio.empty() && m_vpAudio.front()->pts / (double)SOUND_RATE < First)
			m_vpAudio.pop_front();
	}

	// what the file needs to know about the video, everything recorded before is gone then
	bool SetVideoParameters(AVCodecParameters *pParameters)
	{
		const std::unique_lock Lock(m_PacketMutex);
		m_vpVideo.clear();
		avcodec_parameters_free(&m_pVideoParameters);
		m_pVideoParameters = pParameters;
		return pParameters != nullptr;
	}

	bool OpenNvenc(CClipNvenc &Nvenc)
	{
		if(gs_NvencBroken)
			return false;
		// high: the difference to the game can't be seen, even in moving pictures twice as big
		static const float s_aQuality[] = {39.0f, 35.0f, 31.0f};
		static const float s_aQualityAv1[] = {49.0f, 44.0f, 39.0f};
		const auto OnPacket = [this](const CClipNvenc::CPacket &Packet) {
			CPacket pPacket(av_packet_alloc());
			if(!pPacket || av_new_packet(pPacket.get(), (int)Packet.m_Size) < 0)
				return;
			std::memcpy(pPacket->data, Packet.m_pData, Packet.m_Size);
			pPacket->pts = Packet.m_Pts;
			pPacket->dts = Packet.m_Dts;
			pPacket->flags = Packet.m_Key ? AV_PKT_FLAG_KEY : 0;
			StorePacket(std::move(pPacket), true);
		};
		const auto Open = [&](bool WithAv1) {
			const float Quality = (WithAv1 ? s_aQualityAv1 : s_aQuality)[std::clamp(m_Settings.m_Quality, 0, 2)];
			return Nvenc.Open(WithAv1, m_Settings.m_Width, m_Settings.m_Height, m_Settings.m_Fps, Quality, m_Settings.m_MaxRate, OnPacket);
		};
		const bool Av1 = m_Settings.m_Av1 && Open(true);
		if(!Av1 && !Open(false))
			return false;
		AVCodecParameters *pParameters = avcodec_parameters_alloc();
		if(!pParameters)
			return false;
		const std::vector<uint8_t> &vHeader = Nvenc.Header();
		pParameters->codec_type = AVMEDIA_TYPE_VIDEO;
		pParameters->codec_id = Av1 ? AV_CODEC_ID_AV1 : AV_CODEC_ID_H264;
		pParameters->format = AV_PIX_FMT_YUV420P;
		pParameters->width = m_Settings.m_Width;
		pParameters->height = m_Settings.m_Height;
		pParameters->color_range = AVCOL_RANGE_MPEG;
		pParameters->color_primaries = AVCOL_PRI_BT709;
		pParameters->color_trc = AVCOL_TRC_BT709;
		pParameters->color_space = AVCOL_SPC_BT709;
		pParameters->extradata = static_cast<uint8_t *>(av_mallocz(vHeader.size() + AV_INPUT_BUFFER_PADDING_SIZE));
		if(!pParameters->extradata)
		{
			avcodec_parameters_free(&pParameters);
			return false;
		}
		std::memcpy(pParameters->extradata, vHeader.data(), vHeader.size());
		pParameters->extradata_size = (int)vHeader.size();
		return SetVideoParameters(pParameters);
	}

	bool OpenX264(AVCodecContext *&pContext, AVFrame *&pFrame)
	{
		const AVCodec *pCodec = avcodec_find_encoder(AV_CODEC_ID_H264);
		if(!pCodec)
		{
			log_error("clips", "No encoder for H.264");
			return false;
		}
		pContext = avcodec_alloc_context3(pCodec);
		pFrame = av_frame_alloc();
		if(!pContext || !pFrame)
			return false;
		pContext->width = m_Settings.m_Width;
		pContext->height = m_Settings.m_Height;
		pContext->pix_fmt = AV_PIX_FMT_NV12;
		pContext->time_base = {1, m_Settings.m_Fps};
		pContext->framerate = {m_Settings.m_Fps, 1};
		pContext->gop_size = m_Settings.m_Fps * KEY_SECONDS;
		pContext->colorspace = AVCOL_SPC_BT709;
		pContext->color_primaries = AVCOL_PRI_BT709;
		pContext->color_trc = AVCOL_TRC_BT709;
		pContext->color_range = AVCOL_RANGE_MPEG;
		pContext->rc_max_rate = (int64_t)m_Settings.m_MaxRate * 1000;
		pContext->rc_buffer_size = m_Settings.m_MaxRate * 1000 * 2;
		pContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		const double Load = (double)m_Settings.m_Width * m_Settings.m_Height * m_Settings.m_Fps / (1280.0 * 720.0 * 60.0);
		// the game needs the processor more than the video does
		pContext->thread_count = Load <= 1.3 ? 1 : (Load <= 3.0 ? 3 : 6);
		static const char *const s_apCrf[] = {"27", "23", "19"};
		av_opt_set(pContext->priv_data, "preset", Load <= 4.5 ? "veryfast" : "superfast", 0);
		av_opt_set(pContext->priv_data, "forced-idr", "1", 0);
		av_opt_set(pContext->priv_data, "crf", s_apCrf[std::clamp(m_Settings.m_Quality, 0, 2)], 0);
		const int Result = avcodec_open2(pContext, pCodec, nullptr);
		if(Result < 0)
		{
			LogAvError("Could not open the video encoder", Result);
			return false;
		}
		pFrame->format = AV_PIX_FMT_NV12;
		pFrame->width = m_Settings.m_Width;
		pFrame->height = m_Settings.m_Height;
		pFrame->colorspace = AVCOL_SPC_BT709;
		pFrame->color_range = AVCOL_RANGE_MPEG;
		AVCodecParameters *pParameters = avcodec_parameters_alloc();
		if(av_frame_get_buffer(pFrame, 32) < 0 || !pParameters || avcodec_parameters_from_context(pParameters, pContext) < 0)
		{
			avcodec_parameters_free(&pParameters);
			return false;
		}
		return SetVideoParameters(pParameters);
	}

	void VideoThread()
	{
		LowerThreadPriority();
		CColorConverter Converter(m_Settings.m_Width);
		const auto Convert = [&](CPicture &Picture, uint8_t *pY, int StrideY, uint8_t *pUv, int StrideUv) {
			const ptrdiff_t Stride = Picture.m_BottomUp ? -(ptrdiff_t)Picture.m_Stride : (ptrdiff_t)Picture.m_Stride;
			const uint8_t *pFirst = Picture.m_pData + (Picture.m_BottomUp ? Picture.m_Stride * (m_Settings.m_Height - 1) : 0);
			Converter.Convert(pFirst, Stride, m_Settings.m_Height, pY, StrideY, pUv, StrideUv);
			Picture.Release();
		};
		CClipNvenc Nvenc;
		AVCodecContext *pContext = nullptr;
		AVFrame *pFrame = nullptr;
		bool Hardware = OpenNvenc(Nvenc);
		bool Ready = Hardware || OpenX264(pContext, pFrame);
		if(Ready)
			log_info("clips", "Recording %dx%d with %d pictures per second (%s)", m_Settings.m_Width, m_Settings.m_Height, m_Settings.m_Fps, Hardware ? "graphics card" : "processor");
		else
			m_Failed = true;
		int64_t LastKey = -1;

		while(Ready)
		{
			std::unique_ptr<CPicture> pPicture;
			{
				std::unique_lock Lock(m_PictureMutex);
				m_PictureCond.wait(Lock, [&] { return m_Stop || !m_vpPictures.empty(); });
				if(m_vpPictures.empty())
					break;
				pPicture = std::move(m_vpPictures.front());
				m_vpPictures.pop_front();
			}
			// a clip can only start at a key frame: every few seconds, no matter how many pictures these have
			const bool Key = LastKey < 0 || pPicture->m_Index - LastKey >= m_Settings.m_Fps * KEY_SECONDS;
			if(Key)
				LastKey = pPicture->m_Index;
			if(Hardware)
			{
				int Pitch = 0;
				uint8_t *pOut = Nvenc.NextPicture(Pitch);
				if(pOut)
					Convert(*pPicture, pOut, Pitch, pOut + (size_t)Pitch * m_Settings.m_Height, Pitch);
				if(!pOut || !Nvenc.Encode(pPicture->m_Index, Key))
				{
					log_error("clips", "The graphics card doesn't compress the clips anymore, the processor does it from now on");
					gs_NvencBroken = true;
					Hardware = false;
					LastKey = -1;
					Ready = OpenX264(pContext, pFrame);
					if(!Ready)
						m_Failed = true;
				}
			}
			else if(av_frame_make_writable(pFrame) >= 0)
			{
				Convert(*pPicture, pFrame->data[0], pFrame->linesize[0], pFrame->data[1], pFrame->linesize[1]);
				pFrame->pts = pPicture->m_Index;
				pFrame->pict_type = Key ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
				if(avcodec_send_frame(pContext, pFrame) >= 0)
					StorePackets(pContext, true);
			}
			pPicture->Release();
			const std::unique_lock Lock(m_PictureMutex);
			m_vpFreePictures.push_back(std::move(pPicture));
		}
		if(Ready && m_Saving)
		{
			// a file is waiting for the last pictures
			if(Hardware)
				Nvenc.Flush();
			else
			{
				avcodec_send_frame(pContext, nullptr);
				StorePackets(pContext, true);
			}
		}
		{
			// the graphics wait for the pictures they lent
			const std::unique_lock Lock(m_PictureMutex);
			m_vpPictures.clear();
		}
		av_frame_free(&pFrame);
		avcodec_free_context(&pContext);
	}

	AVCodecContext *OpenAudio()
	{
		const AVCodec *pCodec = avcodec_find_encoder(AV_CODEC_ID_AAC);
		AVCodecContext *pContext = pCodec ? avcodec_alloc_context3(pCodec) : nullptr;
		if(!pContext)
			return nullptr;
		pContext->sample_fmt = AV_SAMPLE_FMT_FLTP;
		pContext->sample_rate = SOUND_RATE;
		pContext->time_base = {1, SOUND_RATE};
		pContext->bit_rate = m_Settings.m_AudioRate * 1000;
		pContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		pContext->thread_count = 1;
		av_channel_layout_default(&pContext->ch_layout, 2);
		const int Result = avcodec_open2(pContext, pCodec, nullptr);
		if(Result < 0)
		{
			LogAvError("Could not open the sound encoder", Result);
			avcodec_free_context(&pContext);
		}
		return pContext;
	}

	SDL_AudioDeviceID OpenMic() const
	{
		if(SDL_GetNumAudioDevices(1) == 0)
			return 0;
		SDL_AudioSpec Wanted{}, Got{};
		Wanted.freq = SOUND_RATE;
		Wanted.format = AUDIO_F32SYS;
		Wanted.channels = 2;
		Wanted.samples = 480;
		SDL_AudioDeviceID Device = SDL_OpenAudioDevice(m_Settings.m_MicDevice.empty() ? nullptr : m_Settings.m_MicDevice.c_str(), 1, &Wanted, &Got, 0);
		if(Device == 0)
			log_error("clips", "Could not open the microphone: %s", SDL_GetError());
		else
			SDL_PauseAudioDevice(Device, 0);
		return Device;
	}

	// collects the sound of the microphone and the other programs, mixes everything and compresses it
	void SoundThread()
	{
#if defined(CONF_FAMILY_WINDOWS)
		const HRESULT ComResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		CLoopbackCapture Loopback;
#endif
		constexpr auto RETRY = 5s;
		auto NextLoopbackTry = std::chrono::steady_clock::now();
		auto NextMicTry = NextLoopbackTry;
		SDL_AudioDeviceID Mic = 0;
		std::vector<float> vMic(SOUND_RATE / 5 * 2);

		AVCodecContext *pContext = OpenAudio();
		AVFrame *pFrame = av_frame_alloc();
		bool Ready = pContext && pFrame;
		if(Ready)
		{
			pFrame->format = AV_SAMPLE_FMT_FLTP;
			pFrame->sample_rate = SOUND_RATE;
			pFrame->nb_samples = pContext->frame_size;
			av_channel_layout_copy(&pFrame->ch_layout, &pContext->ch_layout);
			Ready = av_frame_get_buffer(pFrame, 0) >= 0;
		}
		if(Ready)
		{
			const std::unique_lock Lock(m_PacketMutex);
			m_pAudioParameters = avcodec_parameters_alloc();
			Ready = m_pAudioParameters && avcodec_parameters_from_context(m_pAudioParameters, pContext) >= 0;
		}
		std::vector<float> vMix(Ready ? pContext->frame_size * 2 : 0);
		int64_t Place = 0;

		while(Ready && !(m_Stop && !m_Saving))
		{
			const auto Now = std::chrono::steady_clock::now();
#if defined(CONF_FAMILY_WINDOWS)
			if(m_Settings.m_aSources[SOURCE_DESKTOP])
			{
				if(!Loopback.IsOpen() && Now >= NextLoopbackTry)
				{
					NextLoopbackTry = Now + RETRY;
					m_aTracks[SOURCE_DESKTOP].m_Works = Loopback.Open();
					m_DesktopWithGame = Loopback.IsOpen() && Loopback.WithGame();
					if(Loopback.IsOpen())
						log_info("clips", "Recording the sound of %s", Loopback.WithGame() ? "all programs" : "the other programs");
				}
				if(Loopback.IsOpen() && !Loopback.Read([&](const short *pData, int Frames) { m_aTracks[SOURCE_DESKTOP].Push(pData, AV_SAMPLE_FMT_S16, Frames, SOUND_RATE, SoundPlace(time_get_impl())); }))
				{
					Loopback.Close();
					m_aTracks[SOURCE_DESKTOP].m_Works = false;
				}
			}
#endif
			if(m_Settings.m_aSources[SOURCE_MIC])
			{
				if(Mic != 0 && SDL_GetAudioDeviceStatus(Mic) == SDL_AUDIO_STOPPED)
				{
					SDL_CloseAudioDevice(Mic);
					Mic = 0;
					m_aTracks[SOURCE_MIC].m_Works = false;
				}
				if(Mic == 0 && Now >= NextMicTry)
				{
					Mic = OpenMic();
					NextMicTry = std::chrono::steady_clock::now() + RETRY;
				}
				if(Mic != 0)
				{
					const Uint32 Bytes = SDL_DequeueAudio(Mic, vMic.data(), (Uint32)(vMic.size() * sizeof(float)));
					m_aTracks[SOURCE_MIC].Push(vMic.data(), AV_SAMPLE_FMT_FLT, (int)(Bytes / (2 * sizeof(float))), SOUND_RATE, SoundPlace(time_get_impl()));
				}
			}

			const int Frames = pContext->frame_size;
			const int64_t Until = SoundPlace(time_get_impl()) - SOUND_DELAY;
			if(Until - Place > SOUND_RATE * 2)
				Place = Until - Until % Frames; // the computer slept
			while(Place + Frames <= Until)
			{
				std::fill(vMix.begin(), vMix.end(), 0.0f);
				for(int Source = 0; Source < NUM_SOURCES; ++Source)
				{
					if(m_Settings.m_aSources[Source] && !(Source == SOURCE_GAME && m_DesktopWithGame))
						m_aTracks[Source].AddTo(vMix.data(), Place, Frames);
				}
				if(av_frame_make_writable(pFrame) >= 0)
				{
					for(int c = 0; c < 2; ++c)
					{
						float *pOut = reinterpret_cast<float *>(pFrame->data[c]);
						for(int i = 0; i < Frames; ++i)
						{
							// loud sources together: round off instead of crackling
							const float Value = vMix[i * 2 + c];
							const float Loud = std::abs(Value);
							pOut[i] = Loud <= 0.8f ? Value : std::copysign(0.8f + 0.2f * std::tanh((Loud - 0.8f) / 0.2f), Value);
						}
					}
					pFrame->pts = Place;
					if(avcodec_send_frame(pContext, pFrame) >= 0)
						StorePackets(pContext, false);
				}
				Place += Frames;
			}
			std::this_thread::sleep_for(8ms);
		}
		if(Mic != 0)
			SDL_CloseAudioDevice(Mic);
#if defined(CONF_FAMILY_WINDOWS)
		Loopback.Close();
		if(SUCCEEDED(ComResult))
			CoUninitialize();
#endif
		av_frame_free(&pFrame);
		avcodec_free_context(&pContext);
	}

	bool WriteFile(const std::string &Path, std::deque<CPacket> &vpVideo, std::deque<CPacket> &vpAudio)
	{
		AVFormatContext *pFormat = nullptr;
		int Result = avformat_alloc_output_context2(&pFormat, nullptr, "mp4", Path.c_str());
		if(Result < 0 || !pFormat)
		{
			LogAvError("Could not create the file", Result);
			return false;
		}
		AVStream *pVideo = avformat_new_stream(pFormat, nullptr);
		AVStream *pAudio = vpAudio.empty() ? nullptr : avformat_new_stream(pFormat, nullptr);
		bool Success = pVideo && (pAudio || vpAudio.empty());
		if(Success)
		{
			const std::unique_lock Lock(m_PacketMutex);
			Success = avcodec_parameters_copy(pVideo->codecpar, m_pVideoParameters) >= 0 && (!pAudio || avcodec_parameters_copy(pAudio->codecpar, m_pAudioParameters) >= 0);
		}
		const AVRational VideoBase = {1, m_Settings.m_Fps}, AudioBase = {1, SOUND_RATE};
		if(Success)
		{
			pVideo->time_base = VideoBase;
			pVideo->avg_frame_rate = {m_Settings.m_Fps, 1};
			if(pAudio)
				pAudio->time_base = AudioBase;
			Result = avio_open(&pFormat->pb, Path.c_str(), AVIO_FLAG_WRITE);
			Success = Result >= 0;
			if(!Success)
				LogAvError("Could not open the file", Result);
		}
		if(Success)
		{
			AVDictionary *pOptions = nullptr;
			av_dict_set(&pOptions, "movflags", "+faststart", 0); // plays before it is loaded completely
			Result = avformat_write_header(pFormat, &pOptions);
			av_dict_free(&pOptions);
			Success = Result >= 0;
			if(!Success)
				LogAvError("Could not write the file", Result);
		}
		if(Success)
		{
			const int64_t VideoStart = vpVideo.front()->pts;
			const int64_t AudioStart = av_rescale_q(VideoStart, VideoBase, AudioBase);
			while(Success && (!vpVideo.empty() || !vpAudio.empty()))
			{
				const bool Video = vpAudio.empty() || (!vpVideo.empty() && av_compare_ts(vpVideo.front()->dts, VideoBase, vpAudio.front()->dts, AudioBase) <= 0);
				auto &vpPackets = Video ? vpVideo : vpAudio;
				CPacket pPacket = std::move(vpPackets.front());
				vpPackets.pop_front();
				AVStream *pStream = Video ? pVideo : pAudio;
				pPacket->pts -= Video ? VideoStart : AudioStart;
				pPacket->dts -= Video ? VideoStart : AudioStart;
				pPacket->stream_index = pStream->index;
				av_packet_rescale_ts(pPacket.get(), Video ? VideoBase : AudioBase, pStream->time_base);
				Result = av_interleaved_write_frame(pFormat, pPacket.get());
				Success = Result >= 0;
			}
			if(Success)
			{
				Result = av_write_trailer(pFormat);
				Success = Result >= 0;
			}
			if(!Success)
				LogAvError("Could not write the file", Result);
		}
		if(pFormat->pb)
		{
			m_SavedSize = std::max<int64_t>(avio_size(pFormat->pb), 0);
			if(avio_closep(&pFormat->pb) < 0)
				Success = false;
		}
		avformat_free_context(pFormat);
		return Success;
	}

	void SaveThread(std::string Path, int64_t SaveTime)
	{
		LowerThreadPriority();
		const double End = (SaveTime - m_StartTime) / (double)time_freq();
		std::deque<CPacket> vpVideo, vpAudio;
		{
			// the last pictures and the last sound are still on their way
			std::unique_lock Lock(m_PacketMutex);
			m_PacketCond.wait_for(Lock, 2s, [&] {
				return !m_vpVideo.empty() && VideoTime(m_vpVideo.back()->pts) >= End - 0.02 &&
				       (!HasSound() || (!m_vpAudio.empty() && m_vpAudio.back()->pts / (double)SOUND_RATE >= End - 0.03));
			});
			if(!m_vpVideo.empty())
			{
				// a minimized game has no newer pictures: then the last ones there are
				const double Until = std::min(End, VideoTime(m_vpVideo.back()->pts));
				size_t First = 0;
				for(size_t i = 1; i < m_vpVideo.size() && VideoTime(m_vpVideo[i]->pts) <= Until - m_Length; ++i)
				{
					if(m_vpVideo[i]->flags & AV_PKT_FLAG_KEY)
						First = i;
				}
				const double Begin = VideoTime(m_vpVideo[First]->pts);
				for(size_t i = First; i < m_vpVideo.size(); ++i)
					vpVideo.emplace_back(av_packet_clone(m_vpVideo[i].get()));
				const double VideoEnd = VideoTime(m_vpVideo.back()->pts);
				for(const CPacket &pPacket : m_vpAudio)
				{
					const double PacketTime = pPacket->pts / (double)SOUND_RATE;
					if(PacketTime >= Begin && PacketTime <= VideoEnd)
						vpAudio.emplace_back(av_packet_clone(pPacket.get()));
				}
			}
		}
		const auto IsNull = [](const CPacket &pPacket) { return pPacket == nullptr; };
		const bool Success = !vpVideo.empty() && std::none_of(vpVideo.begin(), vpVideo.end(), IsNull) && std::none_of(vpAudio.begin(), vpAudio.end(), IsNull) &&
				     WriteFile(Path, vpVideo, vpAudio);
		if(Success)
		{
			const std::unique_lock Lock(m_PictureMutex);
			log_info("clips", "Saved '%s', %.1f MB. Since the recording started: %d pictures, %d of them left out", Path.c_str(), m_SavedSize / 1000000.0, m_NumPictures, m_NumLeftOut);
		}
		m_SaveResult = Success ? EResult::SAVED : EResult::FAILED;
		m_Saving = false;
		m_PictureCond.notify_all();
	}

	// counted until really everything is closed: that takes a while, the game must not wait for it
	template<typename F>
	void StartThread(F &&Function)
	{
		++m_RunningThreads;
		m_vThreads.emplace_back([this, Function = std::forward<F>(Function)] {
			Function();
			--m_RunningThreads;
		});
	}

public:
	CSoundTrack m_aTracks[NUM_SOURCES];
	std::atomic<int> m_Length{30};
	std::atomic<bool> m_Failed{false};
	std::atomic<bool> m_DesktopWithGame{false};
	std::atomic<EResult> m_SaveResult{EResult::NONE};
	std::atomic<int64_t> m_SavedSize{0};

	explicit CSession(const CSettings &Settings) :
		m_Settings(Settings) {}

	~CSession()
	{
		Join();
		avcodec_parameters_free(&m_pVideoParameters);
		avcodec_parameters_free(&m_pAudioParameters);
	}

	void Start()
	{
		StartThread([this] { VideoThread(); });
		if(HasSound())
			StartThread([this] { SoundThread(); });
	}

	void Stop()
	{
		{
			const std::unique_lock Lock(m_PictureMutex);
			m_Stop = true;
		}
		m_PictureCond.notify_all();
	}

	bool Finished() const { return m_RunningThreads == 0; }

	void Join()
	{
		for(std::thread &Thread : m_vThreads)
		{
			if(Thread.joinable())
				Thread.join();
		}
		m_vThreads.clear();
	}

	bool Save(const char *pPath)
	{
		{
			const std::unique_lock Lock(m_PacketMutex);
			if(m_vpVideo.empty())
				return false;
		}
		if(m_Saving || m_SaveResult != EResult::NONE)
			return false;
		m_Saving = true;
		StartThread([this, Path = std::string(pPath), Now = time_get_impl()] { SaveThread(Path, Now); });
		return true;
	}

	int SecondsReady()
	{
		const std::unique_lock Lock(m_PacketMutex);
		return m_vpVideo.empty() ? 0 : std::min<int>(m_Length, (int)(VideoTime(m_vpVideo.back()->pts) - VideoTime(m_vpVideo.front()->pts)));
	}

	int64_t FrameIndex(int64_t Time) const { return (int64_t)std::floor((Time - m_StartTime) / (double)time_freq() * m_Settings.m_Fps); }

	// true: takes over the picture that is lent with pInUse
	bool PushPicture(const uint8_t *pRgba, int Width, int Height, size_t Stride, bool BottomUp, int64_t Time, const IGraphics::IFrameSink::CInUse &pInUse)
	{
		if(Width != m_Settings.m_Width || Height != m_Settings.m_Height || Time < m_StartTime || m_Stop || m_Failed)
			return false;
		std::unique_ptr<CPicture> pPicture;
		{
			const std::unique_lock Lock(m_PictureMutex);
			++m_NumPictures;
			if(m_vpPictures.size() >= MAX_WAITING && ++m_NumLeftOut)
				return false; // the encoder can't keep up: rather a picture less than a slow game
			if(!m_vpFreePictures.empty())
			{
				pPicture = std::move(m_vpFreePictures.back());
				m_vpFreePictures.pop_back();
			}
		}
		if(!pPicture)
			pPicture = std::make_unique<CPicture>();
		if(pInUse)
			pPicture->m_pData = pRgba;
		else
		{
			pPicture->m_vCopy.resize(Stride * Height);
			std::memcpy(pPicture->m_vCopy.data(), pRgba, Stride * Height);
			pPicture->m_pData = pPicture->m_vCopy.data();
		}
		pPicture->m_pInUse = pInUse;
		pPicture->m_Stride = Stride;
		pPicture->m_BottomUp = BottomUp;
		pPicture->m_Index = FrameIndex(Time);
		{
			const std::unique_lock Lock(m_PictureMutex);
			if(m_Stop || m_Failed)
			{
				pPicture->m_pInUse = nullptr;
				return false; // nobody would take it anymore
			}
			m_vpPictures.push_back(std::move(pPicture));
		}
		m_PictureCond.notify_one();
		return true;
	}

	void PushGameSound(const short *pSamples, int Frames, int Rate)
	{
		// these are mixed right before they are played: they are heard from now on, not until now
		if(m_Settings.m_aSources[SOURCE_GAME] && !m_Stop)
			m_aTracks[SOURCE_GAME].Push(pSamples, AV_SAMPLE_FMT_S16, Frames, Rate, SoundPlace(time_get_impl()) + (int64_t)Frames * SOUND_RATE / Rate);
	}
};

CClipRecorder &CClipRecorder::Get()
{
	static CClipRecorder s_Recorder;
	return s_Recorder;
}

bool CClipRecorder::IsSupported()
{
	return true;
}

std::shared_ptr<CClipRecorder::CSession> CClipRecorder::Session() const
{
	const std::unique_lock Lock(m_SessionMutex);
	return m_pSession;
}

void CClipRecorder::Start(const CSettings &Settings)
{
	Stop();
	if(Settings.m_aSources[SOURCE_MIC] && !SDL_WasInit(SDL_INIT_AUDIO))
		SDL_InitSubSystem(SDL_INIT_AUDIO);
	m_Settings = Settings;
	m_LastFrame = -1;
	auto pSession = std::make_shared<CSession>(Settings);
	pSession->m_Length = m_Length;
	for(int i = 0; i < NUM_SOURCES; ++i)
		pSession->m_aTracks[i].m_Volume = m_aVolumes[i];
	pSession->Start();
	{
		const std::unique_lock Lock(m_SessionMutex);
		m_pSession = std::move(pSession);
	}
	gs_TapGame = Settings.m_aSources[SOURCE_GAME];
}

void CClipRecorder::Stop()
{
	gs_TapGame = false;
	std::shared_ptr<CSession> pSession;
	{
		const std::unique_lock Lock(m_SessionMutex);
		pSession = std::move(m_pSession);
		m_pSession = nullptr;
	}
	if(pSession)
	{
		pSession->Stop();
		m_vpFinishing.push_back(std::move(pSession));
	}
	Reap(false);
}

void CClipRecorder::Reap(bool Wait)
{
	std::erase_if(m_vpFinishing, [&](const std::shared_ptr<CSession> &pSession) {
		if(!Wait && (!pSession->Finished() || pSession->m_SaveResult != EResult::NONE))
			return false;
		pSession->Join();
		return true;
	});
}

void CClipRecorder::Shutdown()
{
	Stop();
	Reap(true);
}

bool CClipRecorder::HasFailed() const
{
	return m_pSession && m_pSession->m_Failed;
}

void CClipRecorder::SetLength(int Seconds)
{
	m_Length = Seconds;
	if(m_pSession)
		m_pSession->m_Length = Seconds;
}

void CClipRecorder::SetVolume(ESource Source, float Volume)
{
	m_aVolumes[Source] = Volume;
	if(m_pSession)
		m_pSession->m_aTracks[Source].m_Volume = Volume;
}

float CClipRecorder::Peak(ESource Source)
{
	return m_pSession ? m_pSession->m_aTracks[Source].m_Peak.exchange(0.0f) : 0.0f;
}

bool CClipRecorder::SourceWorks(ESource Source) const
{
	return m_pSession && m_pSession->m_aTracks[Source].m_Works;
}

int CClipRecorder::SecondsReady() const
{
	return m_pSession ? m_pSession->SecondsReady() : 0;
}

bool CClipRecorder::IsFrameDue(int64_t Now)
{
	if(!m_pSession || m_pSession->m_Failed)
		return false;
	const int64_t Index = m_pSession->FrameIndex(Now);
	if(Index <= m_LastFrame)
		return false;
	m_LastFrame = Index;
	return true;
}

bool CClipRecorder::Save(const char *pCompletePath)
{
	return m_pSession && m_pSession->Save(pCompletePath);
}

CClipRecorder::EResult CClipRecorder::PollResult(int64_t &FileSize)
{
	EResult Result = EResult::NONE;
	if(m_pSession)
	{
		Result = m_pSession->m_SaveResult.exchange(EResult::NONE);
		FileSize = m_pSession->m_SavedSize;
	}
	for(const auto &pSession : m_vpFinishing)
	{
		if(Result != EResult::NONE)
			break;
		Result = pSession->m_SaveResult.exchange(EResult::NONE);
		FileSize = pSession->m_SavedSize;
	}
	Reap(false);
	return Result;
}

void CClipRecorder::TapGameSound(const short *pSamples, int Frames, int Rate)
{
	if(!gs_TapGame)
		return;
	if(const auto pSession = Get().Session())
		pSession->PushGameSound(pSamples, Frames, Rate);
}

void CClipRecorder::OnFrame(const uint8_t *pRgba, int Width, int Height, size_t Stride, bool BottomUp, int64_t Time, const CInUse &pInUse)
{
	const auto pSession = Session();
	if((!pSession || !pSession->PushPicture(pRgba, Width, Height, Stride, BottomUp, Time, pInUse)) && pInUse)
		*pInUse = false;
}

std::vector<std::string> CClipRecorder::Microphones()
{
	std::vector<std::string> vNames;
	if(!SDL_WasInit(SDL_INIT_AUDIO))
		SDL_InitSubSystem(SDL_INIT_AUDIO);
	const int Num = SDL_GetNumAudioDevices(1);
	for(int i = 0; i < Num; ++i)
	{
		if(const char *pName = SDL_GetAudioDeviceName(i, 1))
			vNames.emplace_back(pName);
	}
	return vNames;
}

#else

class CClipRecorder::CSession
{
};

CClipRecorder &CClipRecorder::Get()
{
	static CClipRecorder s_Recorder;
	return s_Recorder;
}
bool CClipRecorder::IsSupported() { return false; }
std::shared_ptr<CClipRecorder::CSession> CClipRecorder::Session() const { return nullptr; }
void CClipRecorder::Start(const CSettings &Settings) {}
void CClipRecorder::Stop() {}
void CClipRecorder::Shutdown() {}
void CClipRecorder::Reap(bool Wait) {}
bool CClipRecorder::HasFailed() const { return false; }
void CClipRecorder::SetLength(int Seconds) {}
void CClipRecorder::SetVolume(ESource Source, float Volume) {}
float CClipRecorder::Peak(ESource Source) { return 0.0f; }
bool CClipRecorder::SourceWorks(ESource Source) const { return false; }
int CClipRecorder::SecondsReady() const { return 0; }
bool CClipRecorder::IsFrameDue(int64_t Now) { return false; }
bool CClipRecorder::Save(const char *pCompletePath) { return false; }
CClipRecorder::EResult CClipRecorder::PollResult(int64_t &FileSize) { return EResult::NONE; }
void CClipRecorder::TapGameSound(const short *pSamples, int Frames, int Rate) {}
void CClipRecorder::OnFrame(const uint8_t *pRgba, int Width, int Height, size_t Stride, bool BottomUp, int64_t Time, const CInUse &pInUse)
{
	if(pInUse)
		*pInUse = false;
}
std::vector<std::string> CClipRecorder::Microphones() { return {}; }

#endif
