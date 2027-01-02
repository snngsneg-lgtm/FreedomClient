#include "picture_wic.h"

#include <base/detect.h>

#if defined(CONF_FAMILY_WINDOWS)

#define IStorage WindowsIStorage // the name is taken
#include <windows.h>
//
#include <objbase.h>
#include <propidl.h>
#include <wincodec.h>
#include <wrl/client.h>
#undef IStorage

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

// the names for these are in a library that isn't linked otherwise
static const GUID WIC_FACTORY = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID WIC_RGBA = {0xf5c7ad2d, 0x6a8d, 0x43dd, {0xa7, 0xa8, 0xa2, 0x99, 0x35, 0x26, 0x1a, 0xe9}};
static const GUID WIC_GIF = {0x1f8a5601, 0x7d4d, 0x4cbd, {0x9c, 0x82, 0x1b, 0xc8, 0xd4, 0xee, 0xb9, 0xa5}};

static int ReadNumber(IWICMetadataQueryReader *pReader, const wchar_t *pName, int Default)
{
	PROPVARIANT Value;
	PropVariantInit(&Value);
	int Result = Default;
	if(pReader && SUCCEEDED(pReader->GetMetadataByName(pName, &Value)))
	{
		if(Value.vt == VT_UI1)
			Result = Value.bVal;
		else if(Value.vt == VT_UI2)
			Result = Value.uiVal;
	}
	PropVariantClear(&Value);
	return Result;
}

static bool Pixels(IWICImagingFactory *pFactory, IWICBitmapSource *pSource, std::vector<uint8_t> &vPixels, UINT &Width, UINT &Height)
{
	ComPtr<IWICFormatConverter> pConverter;
	if(FAILED(pFactory->CreateFormatConverter(&pConverter)) ||
		FAILED(pConverter->Initialize(pSource, WIC_RGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) ||
		FAILED(pConverter->GetSize(&Width, &Height)) || Width == 0 || Height == 0 || Width > 16384 || Height > 16384)
		return false;
	vPixels.resize((size_t)Width * Height * 4);
	return SUCCEEDED(pConverter->CopyPixels(nullptr, Width * 4, (UINT)vPixels.size(), vPixels.data()));
}

static bool LoadStill(IWICImagingFactory *pFactory, IWICBitmapDecoder *pDecoder, int MaxDimension, std::vector<uint8_t> &vPixels, UINT &Width, UINT &Height)
{
	ComPtr<IWICBitmapFrameDecode> pFrame;
	if(FAILED(pDecoder->GetFrame(0, &pFrame)) || FAILED(pFrame->GetSize(&Width, &Height)) || Width == 0 || Height == 0)
		return false;
	ComPtr<IWICBitmapSource> pSource = pFrame;
	const UINT Longest = std::max(Width, Height);
	if(Longest > (UINT)MaxDimension)
	{
		ComPtr<IWICBitmapScaler> pScaler;
		if(FAILED(pFactory->CreateBitmapScaler(&pScaler)) ||
			FAILED(pScaler->Initialize(pSource.Get(), std::max<UINT>((UINT64)Width * MaxDimension / Longest, 1), std::max<UINT>((UINT64)Height * MaxDimension / Longest, 1), WICBitmapInterpolationModeFant)))
			return false;
		pSource = pScaler;
	}
	if(!Pixels(pFactory, pSource.Get(), vPixels, Width, Height))
		return false;
	// photos of phones lie on their side and only say how to turn them
	ComPtr<IWICMetadataQueryReader> pMetadata;
	pFrame->GetMetadataQueryReader(&pMetadata);
	const int Orientation = ReadNumber(pMetadata.Get(), L"/app1/ifd/{ushort=274}", 1);
	if(Orientation == 3 || Orientation == 6 || Orientation == 8)
	{
		const UINT NewWidth = Orientation == 3 ? Width : Height, NewHeight = Orientation == 3 ? Height : Width;
		std::vector<uint8_t> vTurned(vPixels.size());
		for(UINT y = 0; y < Height; ++y)
		{
			for(UINT x = 0; x < Width; ++x)
			{
				const UINT NewX = Orientation == 3 ? Width - 1 - x : (Orientation == 6 ? Height - 1 - y : y);
				const UINT NewY = Orientation == 3 ? Height - 1 - y : (Orientation == 6 ? x : Width - 1 - x);
				std::memcpy(&vTurned[((size_t)NewY * NewWidth + NewX) * 4], &vPixels[((size_t)y * Width + x) * 4], 4);
			}
		}
		vPixels = std::move(vTurned);
		Width = NewWidth;
		Height = NewHeight;
	}
	return true;
}

namespace
{
class CWicPictures : public IPictureReader
{
	bool m_ComReady = false;
	ComPtr<IWICImagingFactory> m_pFactory;
	ComPtr<IWICStream> m_pStream;
	ComPtr<IWICBitmapDecoder> m_pDecoder;
	int m_Next = 0;
	int m_CanvasWidth = 0;
	int m_CanvasHeight = 0;
	int m_Divide = 1;
	// the pictures of a gif only hold what changes: they are put together on a canvas
	std::vector<uint8_t> m_vCanvas, m_vBefore, m_vPicture;

	bool OpenGif(UINT NumFrames, int MaxDimension)
	{
		ComPtr<IWICMetadataQueryReader> pGlobal;
		if(FAILED(m_pDecoder->GetMetadataQueryReader(&pGlobal)))
			return false;
		m_CanvasWidth = ReadNumber(pGlobal.Get(), L"/logscrdesc/Width", 0);
		m_CanvasHeight = ReadNumber(pGlobal.Get(), L"/logscrdesc/Height", 0);
		if(m_CanvasWidth <= 0 || m_CanvasHeight <= 0 || m_CanvasWidth > 8192 || m_CanvasHeight > 8192)
			return false;
		while(std::max(m_CanvasWidth, m_CanvasHeight) / m_Divide > MaxDimension)
			++m_Divide;
		m_Width = std::max(m_CanvasWidth / m_Divide, 1);
		m_Height = std::max(m_CanvasHeight / m_Divide, 1);
		m_NumFrames = (int)NumFrames;
		m_vCanvas.assign((size_t)m_CanvasWidth * m_CanvasHeight * 4, 0);
		return true;
	}

public:
	~CWicPictures() override
	{
		m_pDecoder.Reset();
		m_pStream.Reset();
		m_pFactory.Reset();
		if(m_ComReady)
			CoUninitialize();
	}

	bool Open(const void *pData, size_t Size, int MaxDimension)
	{
		m_ComReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
		UINT NumFrames = 0;
		GUID Container{};
		if(FAILED(CoCreateInstance(WIC_FACTORY, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_pFactory))) ||
			FAILED(m_pFactory->CreateStream(&m_pStream)) ||
			FAILED(m_pStream->InitializeFromMemory(static_cast<BYTE *>(const_cast<void *>(pData)), (DWORD)Size)) ||
			FAILED(m_pFactory->CreateDecoderFromStream(m_pStream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &m_pDecoder)) ||
			FAILED(m_pDecoder->GetFrameCount(&NumFrames)) || NumFrames == 0 || FAILED(m_pDecoder->GetContainerFormat(&Container)))
			return false;
		if(NumFrames > 1 && IsEqualGUID(Container, WIC_GIF) && OpenGif(NumFrames, MaxDimension))
			return true;
		UINT Width, Height;
		if(!LoadStill(m_pFactory.Get(), m_pDecoder.Get(), MaxDimension, m_vPicture, Width, Height))
			return false;
		m_Width = (int)Width;
		m_Height = (int)Height;
		m_NumFrames = 1;
		return true;
	}

	bool Next(std::vector<uint8_t> &vPixels, int &DurationMs) override
	{
		if(m_Next >= m_NumFrames)
			return false;
		if(m_vCanvas.empty())
		{
			++m_Next;
			vPixels = m_vPicture;
			DurationMs = 100;
			return true;
		}
		ComPtr<IWICBitmapFrameDecode> pFrame;
		ComPtr<IWICMetadataQueryReader> pMetadata;
		UINT FrameWidth, FrameHeight;
		if(FAILED(m_pDecoder->GetFrame(m_Next, &pFrame)) || !Pixels(m_pFactory.Get(), pFrame.Get(), m_vPicture, FrameWidth, FrameHeight))
			return false;
		++m_Next;
		pFrame->GetMetadataQueryReader(&pMetadata);
		const int Left = ReadNumber(pMetadata.Get(), L"/imgdesc/Left", 0), Top = ReadNumber(pMetadata.Get(), L"/imgdesc/Top", 0);
		const int Delay = ReadNumber(pMetadata.Get(), L"/grctlext/Delay", 10) * 10;
		const int Disposal = ReadNumber(pMetadata.Get(), L"/grctlext/Disposal", 0);
		DurationMs = Delay < 20 ? 100 : Delay; // like browsers do
		if(Disposal == 3)
			m_vBefore = m_vCanvas;
		const auto ForPixels = [&](auto &&Do) {
			for(int y = std::max(0, -Top); y < (int)FrameHeight && Top + y < m_CanvasHeight; ++y)
			{
				for(int x = std::max(0, -Left); x < (int)FrameWidth && Left + x < m_CanvasWidth; ++x)
					Do(&m_vCanvas[((size_t)(Top + y) * m_CanvasWidth + Left + x) * 4], &m_vPicture[((size_t)y * FrameWidth + x) * 4]);
			}
		};
		ForPixels([](uint8_t *pCanvas, const uint8_t *pPixel) {
			if(pPixel[3] >= 128)
				std::memcpy(pCanvas, pPixel, 4);
		});
		if(m_Divide == 1)
			vPixels = m_vCanvas;
		else
		{
			// the average of the pixels that become one
			vPixels.resize((size_t)m_Width * m_Height * 4);
			const int Num = m_Divide * m_Divide;
			for(int y = 0; y < m_Height; ++y)
			{
				for(int x = 0; x < m_Width; ++x)
				{
					int aSum[4] = {Num / 2, Num / 2, Num / 2, Num / 2};
					for(int py = 0; py < m_Divide; ++py)
					{
						const uint8_t *pRow = &m_vCanvas[((size_t)(y * m_Divide + py) * m_CanvasWidth + (size_t)x * m_Divide) * 4];
						for(int i = 0; i < m_Divide * 4; ++i)
							aSum[i & 3] += pRow[i];
					}
					for(int c = 0; c < 4; ++c)
						vPixels[((size_t)y * m_Width + x) * 4 + c] = (uint8_t)(aSum[c] / Num);
				}
			}
		}
		if(Disposal == 2)
			ForPixels([](uint8_t *pCanvas, const uint8_t *) { pCanvas[3] = 0; }); // the color stays: no dark edges when scaled
		else if(Disposal == 3)
			std::swap(m_vCanvas, m_vBefore);
		return true;
	}

	void Rewind() override
	{
		m_Next = 0;
		std::fill(m_vCanvas.begin(), m_vCanvas.end(), 0);
	}
};
}

std::unique_ptr<IPictureReader> OpenPictureWic(const void *pData, size_t Size, int MaxDimension)
{
	auto pPictures = std::make_unique<CWicPictures>();
	if(!pPictures->Open(pData, Size, MaxDimension))
		return nullptr;
	return pPictures;
}

#else

std::unique_ptr<IPictureReader> OpenPictureWic(const void *pData, size_t Size, int MaxDimension)
{
	(void)pData;
	(void)Size;
	(void)MaxDimension;
	return nullptr;
}

#endif
