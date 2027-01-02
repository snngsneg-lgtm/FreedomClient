#include "picture_upscale.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define UPSCALE_SSE
#endif

float CPictureUpscaler::Scale(int Width, int Height, int ScreenWidth, int ScreenHeight)
{
#if defined(UPSCALE_SSE)
	if(Width <= 0 || Height <= 0)
		return 1.0f;
	constexpr float MaxPixels = 2600000.0f;
	const float Cover = std::max(ScreenWidth / (float)Width, ScreenHeight / (float)Height);
	const float Result = std::min({4.0f, Cover, std::sqrt(MaxPixels / ((float)Width * Height))});
	return Result < 1.3f ? 1.0f : Result;
#else
	return 1.0f;
#endif
}

#if defined(UPSCALE_SSE)

void CPictureUpscaler::Prepare(CTaps &Taps, int Size, int OutSize)
{
	const auto Lanczos = [](float x) {
		constexpr float Pi = 3.14159265f;
		x = std::abs(x);
		if(x < 0.0001f)
			return 1.0f;
		if(x >= 3.0f)
			return 0.0f;
		return 3.0f * std::sin(Pi * x) * std::sin(Pi * x / 3.0f) / (Pi * Pi * x * x);
	};
	if(Taps.m_Size == Size && (int)Taps.m_vFirst.size() == OutSize)
		return;
	Taps.m_Size = Size;
	Taps.m_vFirst.resize(OutSize);
	Taps.m_vLeft.resize(OutSize);
	Taps.m_vPart.resize(OutSize);
	Taps.m_vWeights.resize((size_t)OutSize * TAPS);
	for(int i = 0; i < OutSize; ++i)
	{
		const float Place = (i + 0.5f) * Size / OutSize - 0.5f;
		const int First = (int)std::floor(Place) - 2;
		float aWeights[TAPS], Sum = 0.0f;
		for(int t = 0; t < TAPS; ++t)
			Sum += aWeights[t] = Lanczos(Place - (First + t));
		int Rest = 1 << 14, Biggest = 0;
		int16_t *pWeights = &Taps.m_vWeights[(size_t)i * TAPS];
		for(int t = 0; t < TAPS; ++t)
		{
			pWeights[t] = (int16_t)std::lround(aWeights[t] / Sum * (1 << 14));
			Rest -= pWeights[t];
			if(pWeights[t] > pWeights[Biggest])
				Biggest = t;
		}
		pWeights[Biggest] += Rest;
		Taps.m_vFirst[i] = First;
		const float Inside = std::clamp(Place, 0.0f, (float)(Size - 1));
		Taps.m_vLeft[i] = (int)Inside;
		Taps.m_vPart[i] = (int16_t)std::lround((Inside - (int)Inside) * (1 << 7));
	}
}

static __m128i Load(const uint8_t *pData) { return _mm_loadu_si128(reinterpret_cast<const __m128i *>(pData)); }
static void Store(uint8_t *pData, __m128i Value) { _mm_storeu_si128(reinterpret_cast<__m128i *>(pData), Value); }
static __m128i Difference(__m128i a, __m128i b) { return _mm_or_si128(_mm_subs_epu8(a, b), _mm_subs_epu8(b, a)); }

// Gifs mix their few colors with patterns of dots. Where nearly every pixel differs from its surroundings there is such
// a pattern: there every pixel becomes the average of those around it which have the same color once blurred.
void CPictureUpscaler::Smooth(const uint8_t *pIn, int Width, int Height, int From, int To)
{
	constexpr int Radius = 2;
	constexpr int DOT = 15; // sum of the differences of the three colors
	const size_t Line = (size_t)Width * 4;
	const __m128i Zero = _mm_setzero_si128();
	m_Stride = ((Width + 15) & ~15) + 2 * PAD;
	const size_t Size = (size_t)m_Stride * Height;
	for(int c = 0; c < 3; ++c)
	{
		m_avColors[c].resize(Size);
		m_avBlurred[c].resize(Size);
	}
	m_vDots.resize(Size);
	m_vSmooth.resize(Line * Height);

	for(int y = From; y < To; ++y)
	{
		const uint8_t *pRow = pIn + Line * y;
		uint8_t *apRows[3];
		for(int c = 0; c < 3; ++c)
			apRows[c] = &m_avColors[c][(size_t)m_Stride * y + PAD];
		int x = 0;
		const __m128i Low = _mm_set1_epi32(0xff);
		for(; x + 16 <= Width; x += 16)
		{
			const __m128i p0 = Load(pRow + x * 4), p1 = Load(pRow + x * 4 + 16), p2 = Load(pRow + x * 4 + 32), p3 = Load(pRow + x * 4 + 48);
			const auto Color = [&](int Shift) {
				const auto Part = [&](__m128i p) { return _mm_and_si128(_mm_srli_epi32(p, Shift), Low); };
				return _mm_packus_epi16(_mm_packs_epi32(Part(p0), Part(p1)), _mm_packs_epi32(Part(p2), Part(p3)));
			};
			Store(apRows[0] + x, Color(0));
			Store(apRows[1] + x, Color(8));
			Store(apRows[2] + x, Color(16));
		}
		for(; x < Width; ++x)
		{
			for(int c = 0; c < 3; ++c)
				apRows[c][x] = pRow[x * 4 + c];
		}
		for(uint8_t *pColor : apRows)
		{
			std::memset(pColor - PAD, pColor[0], PAD);
			std::memset(pColor + Width, pColor[Width - 1], m_Stride - PAD - Width);
		}
	}

	int64_t NumDots = 0;
	for(int y = std::max(From - 1, 0); y < std::min(To + 1, Height); ++y)
	{
		const ptrdiff_t Row = (ptrdiff_t)m_Stride * y + PAD, Above = (ptrdiff_t)m_Stride * std::max(y - 1, 0) + PAD, Below = (ptrdiff_t)m_Stride * std::min(y + 1, Height - 1) + PAD;
		for(int x = 0; x < Width; x += 16)
		{
			__m128i All = Zero;
			for(int c = 0; c < 3; ++c)
			{
				const uint8_t *pColors = m_avColors[c].data();
				const uint8_t *pRow = pColors + Row + x, *pAbove = pColors + Above + x, *pBelow = pColors + Below + x;
				const __m128i Middle = Load(pRow);
				const __m128i aOnce[4] = {Load(pAbove - 1), Load(pAbove + 1), Load(pBelow - 1), Load(pBelow + 1)};
				const __m128i aTwice[4] = {Load(pAbove), Load(pBelow), Load(pRow - 1), Load(pRow + 1)};
				const auto Blur = [&](auto &&Half) {
					const __m128i Once = _mm_add_epi16(_mm_add_epi16(Half(aOnce[0]), Half(aOnce[1])), _mm_add_epi16(Half(aOnce[2]), Half(aOnce[3])));
					const __m128i Twice = _mm_add_epi16(_mm_add_epi16(Half(aTwice[0]), Half(aTwice[1])), _mm_add_epi16(Half(aTwice[2]), Half(aTwice[3])));
					const __m128i Sum = _mm_add_epi16(_mm_add_epi16(Once, _mm_slli_epi16(Twice, 1)), _mm_slli_epi16(Half(Middle), 2));
					return _mm_srli_epi16(_mm_add_epi16(Sum, _mm_set1_epi16(8)), 4);
				};
				const __m128i Blurred = _mm_packus_epi16(Blur([&](__m128i v) { return _mm_unpacklo_epi8(v, Zero); }), Blur([&](__m128i v) { return _mm_unpackhi_epi8(v, Zero); }));
				Store(m_avBlurred[c].data() + Row + x, Blurred);
				All = _mm_adds_epu8(All, Difference(Middle, Blurred));
			}
			const __m128i Dots = _mm_and_si128(_mm_cmpeq_epi8(_mm_max_epu8(All, _mm_set1_epi8(DOT)), All), _mm_set1_epi8(1));
			Store(m_vDots.data() + Row + x, Dots);
			const __m128i Sum = _mm_sad_epu8(Dots, Zero);
			NumDots += _mm_cvtsi128_si32(Sum) + _mm_cvtsi128_si32(_mm_srli_si128(Sum, 8));
		}
		std::memset(m_vDots.data() + Row + Width, 0, m_Stride - PAD - Width);
		for(auto &vBlurred : m_avBlurred)
		{
			uint8_t *pRow = vBlurred.data() + Row;
			std::memset(pRow - PAD, pRow[0], PAD);
			std::memset(pRow + Width, pRow[Width - 1], m_Stride - PAD - Width);
		}
	}
	if(From == 0 && To == Height)
		m_HasDots = NumDots >= (int64_t)Width * Height / 50;
	// the average of a pixel changes with those around it
	From = std::max(From - 2 * Radius, 0);
	To = std::min(To + 2 * Radius, Height);
	std::memcpy(&m_vSmooth[Line * From], pIn + Line * From, Line * (To - From));
	if(!m_HasDots || Width < 8 || Height < 8)
		return;

	// number of these pixels in every square of five
	From = std::max(From, Radius);
	To = std::min(To, Height - Radius);
	m_vColumns.assign(m_Stride, 0);
	m_vCounts.resize(m_Stride);
	for(int y = From - Radius; y < From + Radius; ++y)
	{
		for(int x = PAD; x < PAD + Width; ++x)
			m_vColumns[x] += m_vDots[(size_t)m_Stride * y + x];
	}
	for(int y = From; y < To; ++y)
	{
		const uint8_t *pNew = &m_vDots[(size_t)m_Stride * (y + Radius) + PAD], *pOld = y > From ? &m_vDots[(size_t)m_Stride * (y - Radius - 1) + PAD] : nullptr;
		uint8_t *pColumns = &m_vColumns[PAD], *pCounts = &m_vCounts[PAD];
		for(int x = 0; x < Width; x += 16)
		{
			__m128i Sum = _mm_add_epi8(Load(pColumns + x), Load(pNew + x));
			if(pOld)
				Sum = _mm_sub_epi8(Sum, Load(pOld + x));
			Store(pColumns + x, Sum);
		}
		for(int x = 0; x < Width; x += 16)
			Store(pCounts + x, _mm_add_epi8(_mm_add_epi8(_mm_add_epi8(Load(pColumns + x - 2), Load(pColumns + x - 1)), _mm_add_epi8(Load(pColumns + x + 1), Load(pColumns + x + 2))), Load(pColumns + x)));
		std::memset(pCounts, 0, Radius);
		std::memset(pCounts + Width - Radius, 0, m_Stride - PAD - Width + Radius);

		const ptrdiff_t Row = (ptrdiff_t)m_Stride * y + PAD;
		for(int x = 0; x < Width; x += 16)
		{
			// more than 11 of 25: edges and small things have fewer
			const __m128i Blend = _mm_min_epu8(_mm_subs_epu8(Load(pCounts + x), _mm_set1_epi8(11)), _mm_set1_epi8(5));
			if(_mm_movemask_epi8(_mm_cmpeq_epi8(Blend, Zero)) == 0xffff)
				continue;
			const uint8_t *apColors[3], *apBlurred[3];
			__m128i aBlurred[3], aaSums[3][2] = {{Zero, Zero}, {Zero, Zero}, {Zero, Zero}}, aWeights[2] = {Zero, Zero};
			for(int c = 0; c < 3; ++c)
			{
				apColors[c] = m_avColors[c].data() + Row + x;
				apBlurred[c] = m_avBlurred[c].data() + Row + x;
				aBlurred[c] = Load(apBlurred[c]);
			}
			for(int py = -Radius; py <= Radius; ++py)
			{
				for(int px = -Radius; px <= Radius; ++px)
				{
					const ptrdiff_t Offset = (ptrdiff_t)m_Stride * py + px;
					const __m128i Far = _mm_adds_epu8(_mm_adds_epu8(Difference(Load(apBlurred[0] + Offset), aBlurred[0]), Difference(Load(apBlurred[1] + Offset), aBlurred[1])), Difference(Load(apBlurred[2] + Offset), aBlurred[2]));
					const __m128i Near = _mm_subs_epu8(_mm_set1_epi8(80), Far);
					// the sum of all weights is 80 * 81 * 8 at most and fits
					const __m128i Place = _mm_set1_epi16((short)((3 - (px < 0 ? -px : px)) * (3 - (py < 0 ? -py : py)) * 8));
					const __m128i WeightLow = _mm_mullo_epi16(_mm_unpacklo_epi8(Near, Zero), Place), WeightHigh = _mm_mullo_epi16(_mm_unpackhi_epi8(Near, Zero), Place);
					aWeights[0] = _mm_add_epi16(aWeights[0], WeightLow);
					aWeights[1] = _mm_add_epi16(aWeights[1], WeightHigh);
					for(int c = 0; c < 3; ++c)
					{
						const __m128i Color = Load(apColors[c] + Offset);
						aaSums[c][0] = _mm_add_epi16(aaSums[c][0], _mm_mulhi_epu16(_mm_unpacklo_epi8(Zero, Color), WeightLow));
						aaSums[c][1] = _mm_add_epi16(aaSums[c][1], _mm_mulhi_epu16(_mm_unpackhi_epi8(Zero, Color), WeightHigh));
					}
				}
			}
			const auto ToFloats = [&](__m128i Shorts, __m128 *pFloats) {
				pFloats[0] = _mm_cvtepi32_ps(_mm_unpacklo_epi16(Shorts, Zero));
				pFloats[1] = _mm_cvtepi32_ps(_mm_unpackhi_epi16(Shorts, Zero));
			};
			__m128 aTotal[4], aBlend[4];
			ToFloats(aWeights[0], aTotal);
			ToFloats(aWeights[1], aTotal + 2);
			ToFloats(_mm_unpacklo_epi8(Blend, Zero), aBlend);
			ToFloats(_mm_unpackhi_epi8(Blend, Zero), aBlend + 2);
			for(int i = 0; i < 4; ++i)
			{
				aBlend[i] = _mm_mul_ps(aBlend[i], _mm_set1_ps(0.2f));
				aTotal[i] = _mm_div_ps(_mm_mul_ps(aBlend[i], _mm_set1_ps(256.0f)), aTotal[i]);
			}
			__m128i aResult[3];
			for(int c = 0; c < 3; ++c)
			{
				__m128 aSum[4], aOwn[4];
				const __m128i Own = Load(apColors[c]);
				ToFloats(aaSums[c][0], aSum);
				ToFloats(aaSums[c][1], aSum + 2);
				ToFloats(_mm_unpacklo_epi8(Own, Zero), aOwn);
				ToFloats(_mm_unpackhi_epi8(Own, Zero), aOwn + 2);
				__m128i aInts[4];
				for(int i = 0; i < 4; ++i)
					aInts[i] = _mm_cvtps_epi32(_mm_add_ps(_mm_sub_ps(aOwn[i], _mm_mul_ps(aOwn[i], aBlend[i])), _mm_mul_ps(aSum[i], aTotal[i])));
				aResult[c] = _mm_packus_epi16(_mm_packs_epi32(aInts[0], aInts[1]), _mm_packs_epi32(aInts[2], aInts[3]));
			}
			const int Num = std::min(Width - x, 16);
			uint8_t aPixels[64];
			uint8_t *pOut = &m_vSmooth[Line * y + (size_t)x * 4];
			std::memcpy(aPixels, pOut, (size_t)Num * 4);
			const __m128i RedGreenLow = _mm_unpacklo_epi8(aResult[0], aResult[1]), RedGreenHigh = _mm_unpackhi_epi8(aResult[0], aResult[1]);
			const __m128i BlueLow = _mm_unpacklo_epi8(aResult[2], Zero), BlueHigh = _mm_unpackhi_epi8(aResult[2], Zero);
			const __m128i Alpha = _mm_set1_epi32((int)0xff000000u);
			const auto Put = [&](int i, __m128i Pixels) { Store(aPixels + i * 16, _mm_or_si128(_mm_and_si128(Load(aPixels + i * 16), Alpha), Pixels)); };
			Put(0, _mm_unpacklo_epi16(RedGreenLow, BlueLow));
			Put(1, _mm_unpackhi_epi16(RedGreenLow, BlueLow));
			Put(2, _mm_unpacklo_epi16(RedGreenHigh, BlueHigh));
			Put(3, _mm_unpackhi_epi16(RedGreenHigh, BlueHigh));
			std::memcpy(pOut, aPixels, (size_t)Num * 4);
		}
	}
}

void CPictureUpscaler::ScaleRow(const uint8_t *pIn, int Width, int Height, int OutWidth, int Row)
{
	const int Ring = Row % RING;
	if(m_aRingRow[Ring] == Row)
		return;
	m_aRingRow[Ring] = Row;
	const __m128i Zero = _mm_setzero_si128();

	uint8_t *pPixels = m_vPadded.data() + TAPS * 4;
	std::memcpy(pPixels, pIn + (size_t)Row * Width * 4, (size_t)Width * 4);
	for(int i = 1; i <= TAPS; ++i)
	{
		std::memcpy(pPixels - i * 4, pPixels, 4);
		std::memcpy(pPixels + ((size_t)Width - 1 + i) * 4, pPixels + ((size_t)Width - 1) * 4, 4);
	}

	// brightness of the darkest and the brightest pixel around every pixel
	const uint8_t *pLight = m_vLight.data() + (size_t)Row * m_Stride + PAD;
	const uint8_t *pAbove = Row > 0 ? pLight - m_Stride : pLight, *pBelow = Row < Height - 1 ? pLight + m_Stride : pLight;
	uint8_t *pLow = m_vLow.data() + PAD, *pHigh = m_vHigh.data() + PAD;
	for(int x = 0; x < Width; x += 16)
	{
		__m128i Low = Load(pLight + x), High = Low;
		for(const uint8_t *pOther : {pAbove, pLight, pBelow})
		{
			for(int i = -1; i <= 1; ++i)
			{
				const __m128i Other = Load(pOther + x + i);
				Low = _mm_min_epu8(Low, Other);
				High = _mm_max_epu8(High, Other);
			}
		}
		Store(pLow + x, Low);
		Store(pHigh + x, High);
	}
	pLow[Width] = pLow[Width - 1];
	pHigh[Width] = pHigh[Width - 1];

	const CTaps &Across = m_Across;
	int16_t *pOut = m_avRing[Ring].data(), *pRange = m_avRange[Ring].data();
	const __m128i Round = _mm_set1_epi32(1 << 7);
	for(int x = 0; x < OutWidth; ++x)
	{
		const uint8_t *pSource = pPixels + (ptrdiff_t)Across.m_vFirst[x] * 4;
		const int16_t *pWeights = &Across.m_vWeights[(size_t)x * TAPS];
		// two neighbors at a time: red red green green blue blue alpha alpha
		const __m128i First = Load(pSource), Last = _mm_loadl_epi64(reinterpret_cast<const __m128i *>(pSource + 16)), Second = _mm_srli_si128(First, 8);
		const auto Pair = [&](__m128i Pixels, int i) {
			return _mm_madd_epi16(_mm_unpacklo_epi8(_mm_unpacklo_epi8(Pixels, _mm_srli_si128(Pixels, 4)), Zero), _mm_set1_epi32((uint16_t)pWeights[i] | ((uint32_t)(uint16_t)pWeights[i + 1] << 16)));
		};
		const __m128i Sum = _mm_add_epi32(_mm_add_epi32(Pair(First, 0), Pair(Second, 2)), _mm_add_epi32(Pair(Last, 4), Round));
		_mm_storel_epi64(reinterpret_cast<__m128i *>(pOut + (size_t)x * 4), _mm_packs_epi32(_mm_srai_epi32(Sum, 8), Zero)); // * 64
		const int Left = Across.m_vLeft[x], Part = Across.m_vPart[x];
		pRange[x * 2] = (int16_t)(pLow[Left] * (128 - Part) + pLow[Left + 1] * Part); // * 128
		pRange[x * 2 + 1] = (int16_t)(pHigh[Left] * (128 - Part) + pHigh[Left + 1] * Part);
	}
}

void CPictureUpscaler::Run(const uint8_t *pIn, int Width, int Height, uint8_t *pOut, int OutWidth, int OutHeight, bool FewColors, int ChangedFrom, int ChangedTo)
{
	if(ChangedFrom >= ChangedTo)
		return;
	int From = ChangedFrom, To = ChangedTo;
	if(FewColors)
	{
		Smooth(pIn, Width, Height, From, To);
		pIn = m_vSmooth.data();
		From = std::max(From - 4, 0);
		To = std::min(To + 4, Height);
	}
	if(OutWidth == Width && OutHeight == Height)
	{
		std::memcpy(pOut + (size_t)Width * 4 * From, pIn + (size_t)Width * 4 * From, (size_t)Width * 4 * (To - From));
		return;
	}
	Prepare(m_Across, Width, OutWidth);
	Prepare(m_Down, Height, OutHeight);
	m_Stride = ((Width + 15) & ~15) + 2 * PAD;
	m_vLight.resize((size_t)m_Stride * Height);
	m_vLow.resize(m_Stride);
	m_vHigh.resize(m_Stride);
	m_vPadded.resize((size_t)(Width + 2 * TAPS) * 4 + 16);
	for(int i = 0; i < RING; ++i)
	{
		m_aRingRow[i] = -1;
		m_avRing[i].resize(((size_t)OutWidth + 4) * 4);
		m_avRange[i].resize(((size_t)OutWidth + 4) * 2);
	}
	for(int y = From; y < To; ++y)
	{
		const uint8_t *pRow = pIn + (size_t)Width * 4 * y;
		uint8_t *pLight = &m_vLight[(size_t)m_Stride * y + PAD];
		for(int x = 0; x < Width; ++x)
			pLight[x] = (uint8_t)((pRow[x * 4] * 77 + pRow[x * 4 + 1] * 150 + pRow[x * 4 + 2] * 29 + 128) >> 8);
		std::memset(pLight - PAD, pLight[0], PAD);
		std::memset(pLight + Width, pLight[Width - 1], m_Stride - PAD - Width);
	}
	From = std::max(From - 1, 0);
	To = std::min(To + 1, Height);

	// the stronger it was scaled the wider the edges have become
	const __m128 Strength = _mm_set1_ps(std::clamp((OutHeight / (float)Height - 1.0f) * 0.5f, 0.0f, 1.0f));
	const __m128 Zero = _mm_setzero_ps(), One = _mm_set1_ps(1.0f), Half = _mm_set1_ps(0.5f);
	const __m128 ColorScale = _mm_set1_ps(1.0f / (1 << 20)), RangeScale = _mm_set1_ps(1.0f / (1 << 14));
	for(int y = 0; y < OutHeight; ++y)
	{
		const int First = m_Down.m_vFirst[y];
		if(First + TAPS <= From || First >= To)
			continue;
		const int16_t *apRows[TAPS];
		for(int t = 0; t < TAPS; ++t)
		{
			const int Row = std::clamp(First + t, 0, Height - 1);
			ScaleRow(pIn, Width, Height, OutWidth, Row);
			apRows[t] = m_avRing[Row % RING].data();
		}
		__m128i aWeights[TAPS / 2];
		for(int t = 0; t < TAPS / 2; ++t)
		{
			const int16_t *pWeights = &m_Down.m_vWeights[(size_t)y * TAPS + t * 2];
			aWeights[t] = _mm_set1_epi32((uint16_t)pWeights[0] | ((uint32_t)(uint16_t)pWeights[1] << 16));
		}
		const int Top = m_Down.m_vLeft[y], Bottom = std::min(Top + 1, Height - 1), Part = m_Down.m_vPart[y];
		const __m128i Parts = _mm_set1_epi32((128 - Part) | (Part << 16));
		const int16_t *pTop = m_avRange[Top % RING].data(), *pBottom = m_avRange[Bottom % RING].data();
		uint8_t *pResult = pOut + (size_t)OutWidth * 4 * y;
		const auto LoadShorts = [](const int16_t *pData) { return _mm_loadu_si128(reinterpret_cast<const __m128i *>(pData)); };
		for(int x = 0; x < OutWidth; x += 4)
		{
			__m128 aPixels[4];
			for(int i = 0; i < 2; ++i)
			{
				const size_t Offset = (size_t)x * 4 + i * 8;
				__m128i Low = _mm_setzero_si128(), High = Low;
				for(int t = 0; t < TAPS / 2; ++t)
				{
					const __m128i a = LoadShorts(apRows[t * 2] + Offset), b = LoadShorts(apRows[t * 2 + 1] + Offset);
					Low = _mm_add_epi32(Low, _mm_madd_epi16(_mm_unpacklo_epi16(a, b), aWeights[t]));
					High = _mm_add_epi32(High, _mm_madd_epi16(_mm_unpackhi_epi16(a, b), aWeights[t]));
				}
				aPixels[i * 2] = _mm_mul_ps(_mm_cvtepi32_ps(Low), ColorScale);
				aPixels[i * 2 + 1] = _mm_mul_ps(_mm_cvtepi32_ps(High), ColorScale);
			}
			__m128 r = aPixels[0], g = aPixels[1], b = aPixels[2], a = aPixels[3];
			_MM_TRANSPOSE4_PS(r, g, b, a);
			const __m128i TopRange = LoadShorts(pTop + (size_t)x * 2), BottomRange = LoadShorts(pBottom + (size_t)x * 2);
			const __m128 RangeA = _mm_mul_ps(_mm_cvtepi32_ps(_mm_madd_epi16(_mm_unpacklo_epi16(TopRange, BottomRange), Parts)), RangeScale);
			const __m128 RangeB = _mm_mul_ps(_mm_cvtepi32_ps(_mm_madd_epi16(_mm_unpackhi_epi16(TopRange, BottomRange), Parts)), RangeScale);
			const __m128 Low = _mm_shuffle_ps(RangeA, RangeB, _MM_SHUFFLE(2, 0, 2, 0)), High = _mm_shuffle_ps(RangeA, RangeB, _MM_SHUFFLE(3, 1, 3, 1));

			// between the two sides of an edge: closer to the side it is on. Nothing goes beyond them (no halos)
			const __m128 Light = _mm_add_ps(_mm_add_ps(_mm_mul_ps(r, _mm_set1_ps(77.0f / 256.0f)), _mm_mul_ps(g, _mm_set1_ps(150.0f / 256.0f))), _mm_mul_ps(b, _mm_set1_ps(29.0f / 256.0f)));
			const __m128 Range = _mm_max_ps(_mm_sub_ps(High, Low), One);
			const __m128 t = _mm_min_ps(_mm_max_ps(_mm_div_ps(_mm_sub_ps(Light, Low), Range), Zero), One);
			const __m128 Steep = _mm_mul_ps(_mm_mul_ps(t, t), _mm_sub_ps(_mm_set1_ps(3.0f), _mm_add_ps(t, t)));
			const __m128 Edge = _mm_mul_ps(_mm_min_ps(_mm_max_ps(_mm_mul_ps(_mm_sub_ps(Range, _mm_set1_ps(10.0f)), _mm_set1_ps(1.0f / 30.0f)), Zero), One), Strength);
			const __m128 Change = _mm_add_ps(_mm_sub_ps(_mm_add_ps(Low, _mm_mul_ps(_mm_add_ps(t, _mm_mul_ps(_mm_sub_ps(Steep, t), Edge)), Range)), Light), Half);
			r = _mm_add_ps(r, Change);
			g = _mm_add_ps(g, Change);
			b = _mm_add_ps(b, Change);
			a = _mm_add_ps(a, Half);
			_MM_TRANSPOSE4_PS(r, g, b, a);
			// packing keeps everything between 0 and 255
			const __m128i Pixels = _mm_packus_epi16(_mm_packs_epi32(_mm_cvttps_epi32(r), _mm_cvttps_epi32(g)), _mm_packs_epi32(_mm_cvttps_epi32(b), _mm_cvttps_epi32(a)));
			if(x + 4 <= OutWidth)
				Store(pResult + (size_t)x * 4, Pixels);
			else
			{
				uint8_t aRest[16];
				Store(aRest, Pixels);
				std::memcpy(pResult + (size_t)x * 4, aRest, (size_t)(OutWidth - x) * 4);
			}
		}
	}
}

#else

void CPictureUpscaler::Run(const uint8_t *pIn, int Width, int Height, uint8_t *pOut, int OutWidth, int OutHeight, bool FewColors, int ChangedFrom, int ChangedTo)
{
	if(ChangedFrom < ChangedTo && OutWidth == Width && OutHeight == Height)
		std::memcpy(pOut + (size_t)Width * 4 * ChangedFrom, pIn + (size_t)Width * 4 * ChangedFrom, (size_t)Width * 4 * (ChangedTo - ChangedFrom));
}

#endif
