#include "clip_nvenc.h"

#include <base/detect.h>
#include <base/log.h>

#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_VIDEORECORDER)

#if !defined(NOBITMAP)
#define NOBITMAP
#endif
#include <windows.h>
//
#include <d3d11.h>
#include <dxgi.h>
#include <engine/external/nvenc/nvEncodeAPI.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <deque>

using Microsoft::WRL::ComPtr;

static std::atomic<bool> gs_CanAv1{false};

class CClipNvenc::CImpl
{
	static constexpr int NUM_SPARE_BUFFERS = 3;

	NV_ENCODE_API_FUNCTION_LIST m_Api{};
	ComPtr<ID3D11Device> m_pDevice;
	void *m_pEncoder = nullptr;
	std::vector<NV_ENC_INPUT_PTR> m_vpInputs;
	std::vector<NV_ENC_OUTPUT_PTR> m_vpOutputs;
	uint32_t m_Pitch = 0;
	bool m_Locked = false;
	bool m_Av1 = false;
	GUID m_Codec{};
	int m_Width = 0;
	int m_Height = 0;
	int m_NumBFrames = 0;
	int m_OutputDelay = 0;
	int64_t m_NumSent = 0;
	int64_t m_NumReceived = 0;
	std::deque<int64_t> m_vTimes; // of the pictures that were sent, for the decoding times
	FPacket m_OnPacket;

	bool Check(NVENCSTATUS Status, const char *pWhat) const
	{
		if(Status == NV_ENC_SUCCESS)
			return true;
		log_info("clips", "NVENC: %s failed (%d)", pWhat, (int)Status);
		return false;
	}

	bool LoadApi()
	{
		// stays loaded
#if defined(_WIN64)
		HMODULE pLibrary = LoadLibraryExW(L"nvEncodeAPI64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
		HMODULE pLibrary = LoadLibraryExW(L"nvEncodeAPI.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#endif
		if(!pLibrary)
			return false;
		const auto pfnMaxVersion = reinterpret_cast<NVENCSTATUS(NVENCAPI *)(uint32_t *)>(reinterpret_cast<void *>(GetProcAddress(pLibrary, "NvEncodeAPIGetMaxSupportedVersion")));
		const auto pfnCreateInstance = reinterpret_cast<NVENCSTATUS(NVENCAPI *)(NV_ENCODE_API_FUNCTION_LIST *)>(reinterpret_cast<void *>(GetProcAddress(pLibrary, "NvEncodeAPICreateInstance")));
		uint32_t MaxVersion = 0;
		if(!pfnMaxVersion || !pfnCreateInstance || pfnMaxVersion(&MaxVersion) != NV_ENC_SUCCESS)
			return false;
		if(MaxVersion < ((NVENCAPI_MAJOR_VERSION << 4) | NVENCAPI_MINOR_VERSION))
		{
			log_info("clips", "NVENC: the graphics driver is too old");
			return false;
		}
		m_Api.version = NV_ENCODE_API_FUNCTION_LIST_VER;
		return Check(pfnCreateInstance(&m_Api), "loading");
	}

	bool CreateDevice()
	{
		HMODULE pDxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		HMODULE pD3d11 = LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if(!pDxgi || !pD3d11)
			return false;
		const auto pfnCreateFactory = reinterpret_cast<HRESULT(WINAPI *)(REFIID, void **)>(reinterpret_cast<void *>(GetProcAddress(pDxgi, "CreateDXGIFactory1")));
		const auto pfnCreateDevice = reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(reinterpret_cast<void *>(GetProcAddress(pD3d11, "D3D11CreateDevice")));
		ComPtr<IDXGIFactory1> pFactory;
		if(!pfnCreateFactory || !pfnCreateDevice || FAILED(pfnCreateFactory(IID_PPV_ARGS(&pFactory))))
			return false;
		ComPtr<IDXGIAdapter1> pAdapter;
		for(UINT i = 0; pFactory->EnumAdapters1(i, &pAdapter) == S_OK; ++i)
		{
			DXGI_ADAPTER_DESC1 Desc{};
			if(SUCCEEDED(pAdapter->GetDesc1(&Desc)) && Desc.VendorId == 0x10DE)
			{
				const UINT Flags = D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
				if(SUCCEEDED(pfnCreateDevice(pAdapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, Flags, nullptr, 0, D3D11_SDK_VERSION, &m_pDevice, nullptr, nullptr)))
					return true;
			}
			pAdapter.Reset();
		}
		return false;
	}

	int Capability(NV_ENC_CAPS Capability)
	{
		NV_ENC_CAPS_PARAM Param{};
		Param.version = NV_ENC_CAPS_PARAM_VER;
		Param.capsToQuery = Capability;
		int Value = 0;
		return m_Api.nvEncGetEncodeCaps(m_pEncoder, m_Codec, &Param, &Value) == NV_ENC_SUCCESS ? Value : 0;
	}

	bool ReceivePackets(bool All)
	{
		const int64_t End = All ? m_NumSent : m_NumSent - m_OutputDelay;
		for(; m_NumReceived < End; ++m_NumReceived)
		{
			NV_ENC_LOCK_BITSTREAM Lock{};
			Lock.version = NV_ENC_LOCK_BITSTREAM_VER;
			Lock.outputBitstream = m_vpOutputs[m_NumReceived % m_vpOutputs.size()];
			if(!Check(m_Api.nvEncLockBitstream(m_pEncoder, &Lock), "receiving"))
				return false;
			CPacket Packet;
			Packet.m_pData = static_cast<const uint8_t *>(Lock.bitstreamBufferPtr);
			Packet.m_Size = Lock.bitstreamSizeInBytes;
			Packet.m_Pts = (int64_t)Lock.outputTimeStamp;
			Packet.m_Key = Lock.pictureType == NV_ENC_PIC_TYPE_IDR;
			// a picture is at most as many places away from its place in the order they are shown as there are b-frames
			// (AV1 hides that in its packets, they arrive in the order they are shown)
			if(m_Av1)
				Packet.m_Dts = Packet.m_Pts;
			else if(m_NumReceived < m_NumBFrames)
				Packet.m_Dts = m_vTimes.front() - (m_NumBFrames - m_NumReceived);
			else
			{
				Packet.m_Dts = m_vTimes.front();
				m_vTimes.pop_front();
			}
			m_OnPacket(Packet);
			if(!Check(m_Api.nvEncUnlockBitstream(m_pEncoder, Lock.outputBitstream), "receiving"))
				return false;
		}
		return true;
	}

public:
	std::vector<uint8_t> m_vHeader;

	~CImpl()
	{
		if(!m_pEncoder)
			return;
		if(m_Locked)
			m_Api.nvEncUnlockInputBuffer(m_pEncoder, m_vpInputs[m_NumSent % m_vpInputs.size()]);
		if(m_NumSent > m_NumReceived)
			SendEnd();
		for(NV_ENC_INPUT_PTR pInput : m_vpInputs)
			m_Api.nvEncDestroyInputBuffer(m_pEncoder, pInput);
		for(NV_ENC_OUTPUT_PTR pOutput : m_vpOutputs)
			m_Api.nvEncDestroyBitstreamBuffer(m_pEncoder, pOutput);
		m_Api.nvEncDestroyEncoder(m_pEncoder);
	}

	bool HasCodec(const GUID &Wanted)
	{
		uint32_t Count = 0;
		if(m_Api.nvEncGetEncodeGUIDCount(m_pEncoder, &Count) != NV_ENC_SUCCESS || Count == 0)
			return false;
		std::vector<GUID> vCodecs(Count);
		if(m_Api.nvEncGetEncodeGUIDs(m_pEncoder, vCodecs.data(), Count, &Count) != NV_ENC_SUCCESS)
			return false;
		return std::any_of(vCodecs.begin(), vCodecs.end(), [&](const GUID &Codec) { return IsEqualGUID(Codec, Wanted); });
	}

	bool Open(bool Av1, int Width, int Height, int Fps, float Quality, int MaxRate, FPacket &&OnPacket)
	{
		m_Av1 = Av1;
		m_Codec = Av1 ? NV_ENC_CODEC_AV1_GUID : NV_ENC_CODEC_H264_GUID;
		m_Width = Width;
		m_Height = Height;
		m_OnPacket = std::move(OnPacket);
		if(!LoadApi() || !CreateDevice())
			return false;

		NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS Session{};
		Session.version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER;
		Session.deviceType = NV_ENC_DEVICE_TYPE_DIRECTX;
		Session.device = m_pDevice.Get();
		Session.apiVersion = NVENCAPI_VERSION;
		if(!Check(m_Api.nvEncOpenEncodeSessionEx(&Session, &m_pEncoder), "opening"))
			return false;
		gs_CanAv1 = HasCodec(NV_ENC_CODEC_AV1_GUID);
		if(!HasCodec(m_Codec) || Width > Capability(NV_ENC_CAPS_WIDTH_MAX) || Height > Capability(NV_ENC_CAPS_HEIGHT_MAX))
			return false;

		const GUID Preset = NV_ENC_PRESET_P6_GUID;
		constexpr NV_ENC_TUNING_INFO Tuning = NV_ENC_TUNING_INFO_HIGH_QUALITY;
		NV_ENC_PRESET_CONFIG PresetConfig{};
		PresetConfig.version = NV_ENC_PRESET_CONFIG_VER;
		PresetConfig.presetCfg.version = NV_ENC_CONFIG_VER;
		if(!Check(m_Api.nvEncGetEncodePresetConfigEx(m_pEncoder, m_Codec, Preset, Tuning, &PresetConfig), "configuring"))
			return false;

		NV_ENC_CONFIG Config = PresetConfig.presetCfg;
		Config.profileGUID = Av1 ? NV_ENC_AV1_PROFILE_MAIN_GUID : NV_ENC_H264_PROFILE_HIGH_GUID;
		m_NumBFrames = std::clamp(Capability(NV_ENC_CAPS_NUM_MAX_BFRAMES), 0, 3);
		Config.frameIntervalP = m_NumBFrames + 1;
		Config.gopLength = Fps * 10; // the key frames are asked for

		NV_ENC_RC_PARAMS &Rate = Config.rcParams;
		Rate.rateControlMode = NV_ENC_PARAMS_RC_VBR;
		Rate.averageBitRate = 0;
		Rate.maxBitRate = MaxRate * 1000;
		Rate.vbvBufferSize = MaxRate * 2000;
		Rate.vbvInitialDelay = 0;
		Quality = std::clamp(Quality, 1.0f, 51.0f);
		Rate.targetQuality = (uint8_t)Quality;
		Rate.targetQualityLSB = (uint8_t)((Quality - (int)Quality) * 256.0f);
		Rate.enableAQ = 1;
		Rate.aqStrength = 4; // the graphics of the game are flat: more only makes the files bigger
		Rate.enableTemporalAQ = Capability(NV_ENC_CAPS_SUPPORT_TEMPORAL_AQ) != 0;
		Rate.enableLookahead = 0; // the same size without it
		Rate.lookaheadDepth = 0;
		Rate.multiPass = NV_ENC_TWO_PASS_QUARTER_RESOLUTION;

		const bool ReferToMiddle = m_NumBFrames >= 2 && (Capability(NV_ENC_CAPS_SUPPORT_BFRAME_REF_MODE) & 2) != 0;
		const NV_ENC_BFRAME_REF_MODE BFrameReferences = ReferToMiddle ? NV_ENC_BFRAME_REF_MODE_MIDDLE : NV_ENC_BFRAME_REF_MODE_DISABLED;
		if(Av1)
		{
			NV_ENC_CONFIG_AV1 &CodecConfig = Config.encodeCodecConfig.av1Config;
			CodecConfig.idrPeriod = Config.gopLength;
			CodecConfig.repeatSeqHdr = 1; // a player can start at every key frame
			CodecConfig.chromaFormatIDC = 1;
			CodecConfig.useBFramesAsRef = BFrameReferences;
			CodecConfig.colorPrimaries = NV_ENC_VUI_COLOR_PRIMARIES_BT709;
			CodecConfig.transferCharacteristics = NV_ENC_VUI_TRANSFER_CHARACTERISTIC_BT709;
			CodecConfig.matrixCoefficients = NV_ENC_VUI_MATRIX_COEFFS_BT709;
			CodecConfig.colorRange = 0;
			CodecConfig.chromaSamplePosition = 1;
		}
		else
		{
			NV_ENC_CONFIG_H264 &CodecConfig = Config.encodeCodecConfig.h264Config;
			CodecConfig.idrPeriod = Config.gopLength;
			CodecConfig.repeatSPSPPS = 0;
			CodecConfig.useBFramesAsRef = BFrameReferences;
			CodecConfig.entropyCodingMode = NV_ENC_H264_ENTROPY_CODING_MODE_CABAC;
			NV_ENC_CONFIG_H264_VUI_PARAMETERS &Vui = CodecConfig.h264VUIParameters;
			Vui.videoSignalTypePresentFlag = 1;
			Vui.videoFormat = NV_ENC_VUI_VIDEO_FORMAT_UNSPECIFIED;
			Vui.videoFullRangeFlag = 0;
			Vui.colourDescriptionPresentFlag = 1;
			Vui.colourPrimaries = NV_ENC_VUI_COLOR_PRIMARIES_BT709;
			Vui.transferCharacteristics = NV_ENC_VUI_TRANSFER_CHARACTERISTIC_BT709;
			Vui.colourMatrix = NV_ENC_VUI_MATRIX_COEFFS_BT709;
		}

		NV_ENC_INITIALIZE_PARAMS Init{};
		Init.version = NV_ENC_INITIALIZE_PARAMS_VER;
		Init.encodeGUID = m_Codec;
		Init.presetGUID = Preset;
		Init.tuningInfo = Tuning;
		Init.encodeWidth = Init.darWidth = Init.maxEncodeWidth = Width;
		Init.encodeHeight = Init.darHeight = Init.maxEncodeHeight = Height;
		Init.frameRateNum = Fps;
		Init.frameRateDen = 1;
		Init.enablePTD = 1;
		Init.encodeConfig = &Config;
		if(!Check(m_Api.nvEncInitializeEncoder(m_pEncoder, &Init), "starting"))
			return false;

		const int NumBuffers = Config.frameIntervalP + NUM_SPARE_BUFFERS;
		m_OutputDelay = NumBuffers - 1;
		for(int i = 0; i < NumBuffers; ++i)
		{
			NV_ENC_CREATE_INPUT_BUFFER Input{};
			Input.version = NV_ENC_CREATE_INPUT_BUFFER_VER;
			Input.width = Width;
			Input.height = Height;
			Input.bufferFmt = NV_ENC_BUFFER_FORMAT_NV12;
			if(!Check(m_Api.nvEncCreateInputBuffer(m_pEncoder, &Input), "memory for the pictures"))
				return false;
			m_vpInputs.push_back(Input.inputBuffer);
			NV_ENC_CREATE_BITSTREAM_BUFFER Output{};
			Output.version = NV_ENC_CREATE_BITSTREAM_BUFFER_VER;
			if(!Check(m_Api.nvEncCreateBitstreamBuffer(m_pEncoder, &Output), "memory for the video"))
				return false;
			m_vpOutputs.push_back(Output.bitstreamBuffer);
		}

		uint32_t HeaderSize = 0;
		m_vHeader.resize(NV_MAX_SEQ_HDR_LEN);
		NV_ENC_SEQUENCE_PARAM_PAYLOAD Payload{};
		Payload.version = NV_ENC_SEQUENCE_PARAM_PAYLOAD_VER;
		Payload.inBufferSize = (uint32_t)m_vHeader.size();
		Payload.spsppsBuffer = m_vHeader.data();
		Payload.outSPSPPSPayloadSize = &HeaderSize;
		if(!Check(m_Api.nvEncGetSequenceParams(m_pEncoder, &Payload), "the header"))
			return false;
		m_vHeader.resize(HeaderSize);
		return HeaderSize > 0;
	}

	uint8_t *NextPicture(int &Pitch)
	{
		NV_ENC_LOCK_INPUT_BUFFER Lock{};
		Lock.version = NV_ENC_LOCK_INPUT_BUFFER_VER;
		Lock.inputBuffer = m_vpInputs[m_NumSent % m_vpInputs.size()];
		if(!Check(m_Api.nvEncLockInputBuffer(m_pEncoder, &Lock), "the next picture"))
			return nullptr;
		m_Locked = true;
		m_Pitch = Lock.pitch;
		Pitch = (int)Lock.pitch;
		return static_cast<uint8_t *>(Lock.bufferDataPtr);
	}

	bool Encode(int64_t Time, bool Key)
	{
		const size_t Buffer = m_NumSent % m_vpInputs.size();
		m_Locked = false;
		if(!Check(m_Api.nvEncUnlockInputBuffer(m_pEncoder, m_vpInputs[Buffer]), "sending"))
			return false;
		NV_ENC_PIC_PARAMS Picture{};
		Picture.version = NV_ENC_PIC_PARAMS_VER;
		Picture.inputWidth = m_Width;
		Picture.inputHeight = m_Height;
		Picture.inputPitch = m_Pitch;
		Picture.encodePicFlags = Key ? NV_ENC_PIC_FLAG_FORCEIDR : 0;
		Picture.frameIdx = (uint32_t)m_NumSent;
		Picture.inputTimeStamp = (uint64_t)Time;
		Picture.inputDuration = 1;
		Picture.inputBuffer = m_vpInputs[Buffer];
		Picture.outputBitstream = m_vpOutputs[Buffer];
		Picture.bufferFmt = NV_ENC_BUFFER_FORMAT_NV12;
		Picture.pictureStruct = NV_ENC_PIC_STRUCT_FRAME;
		const NVENCSTATUS Status = m_Api.nvEncEncodePicture(m_pEncoder, &Picture);
		if(Status != NV_ENC_ERR_NEED_MORE_INPUT && !Check(Status, "sending"))
			return false;
		m_vTimes.push_back(Time);
		++m_NumSent;
		return ReceivePackets(false);
	}

	bool SendEnd()
	{
		NV_ENC_PIC_PARAMS Picture{};
		Picture.version = NV_ENC_PIC_PARAMS_VER;
		Picture.encodePicFlags = NV_ENC_PIC_FLAG_EOS;
		return Check(m_Api.nvEncEncodePicture(m_pEncoder, &Picture), "finishing");
	}

	bool Flush()
	{
		return SendEnd() && ReceivePackets(true);
	}
};

CClipNvenc::CClipNvenc() = default;
CClipNvenc::~CClipNvenc() = default;

bool CClipNvenc::Open(bool Av1, int Width, int Height, int Fps, float Quality, int MaxRate, FPacket &&OnPacket)
{
	m_pImpl = std::make_unique<CImpl>();
	if(m_pImpl->Open(Av1, Width, Height, Fps, Quality, MaxRate, std::move(OnPacket)))
		return true;
	m_pImpl = nullptr;
	return false;
}

const std::vector<uint8_t> &CClipNvenc::Header() const
{
	return m_pImpl->m_vHeader;
}

uint8_t *CClipNvenc::NextPicture(int &Pitch)
{
	return m_pImpl->NextPicture(Pitch);
}

bool CClipNvenc::Encode(int64_t Time, bool Key)
{
	return m_pImpl->Encode(Time, Key);
}

bool CClipNvenc::Flush()
{
	return m_pImpl->Flush();
}

bool CClipNvenc::CanAv1()
{
	return gs_CanAv1;
}

#else

class CClipNvenc::CImpl
{
public:
	std::vector<uint8_t> m_vHeader;
};

CClipNvenc::CClipNvenc() = default;
CClipNvenc::~CClipNvenc() = default;
bool CClipNvenc::Open(bool Av1, int Width, int Height, int Fps, float Quality, int MaxRate, FPacket &&OnPacket) { return false; }
const std::vector<uint8_t> &CClipNvenc::Header() const { return m_pImpl->m_vHeader; }
uint8_t *CClipNvenc::NextPicture(int &Pitch) { return nullptr; }
bool CClipNvenc::Encode(int64_t Time, bool Key) { return false; }
bool CClipNvenc::Flush() { return false; }
bool CClipNvenc::CanAv1() { return false; }

#endif
