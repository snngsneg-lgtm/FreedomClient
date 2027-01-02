#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_PICTURE_UPSCALE_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_PICTURE_UPSCALE_H

#include <cstdint>
#include <vector>

// Freedom: makes small pictures bigger without them becoming blurry: takes away the dots of the few colors of a gif,
// scales with a good filter and makes the edges narrow again. Keeps its memory for the next picture of an animation.
// Without SSE2 (ARM) the pictures stay as they are, the graphics card scales them.
class CPictureUpscaler
{
public:
	// 1 if it is big enough for this screen
	static float Scale(int Width, int Height, int ScreenWidth, int ScreenHeight);
	// RGBA, OutWidth * OutHeight * 4 bytes in pOut. Only the rows of the picture from ChangedFrom up to ChangedTo are
	// different from the last call with this pOut: the rest is left as it is. Everything has to be done the first time.
	void Run(const uint8_t *pIn, int Width, int Height, uint8_t *pOut, int OutWidth, int OutHeight, bool FewColors, int ChangedFrom, int ChangedTo);

private:
	static constexpr int TAPS = 6;
	static constexpr int RING = 8; // rows that are kept while scaling, at least TAPS
	static constexpr int PAD = 16;

	class CTaps
	{
	public:
		std::vector<int> m_vFirst; // place of the first of the pixels
		std::vector<int16_t> m_vWeights; // 1 << 14 in total
		std::vector<int> m_vLeft; // the same without a filter: between this one and the next
		std::vector<int16_t> m_vPart; // up to 1 << 7
		int m_Size = 0;
	};
	static void Prepare(CTaps &Taps, int Size, int OutSize);
	void Smooth(const uint8_t *pIn, int Width, int Height, int From, int To);
	void ScaleRow(const uint8_t *pIn, int Width, int Height, int OutWidth, int Row);

	CTaps m_Across, m_Down;
	bool m_HasDots = false;
	// red, green and blue on their own, with PAD pixels on both sides
	int m_Stride = 0;
	std::vector<uint8_t> m_avColors[3], m_avBlurred[3], m_vDots;
	std::vector<uint8_t> m_vColumns, m_vCounts, m_vSmooth;
	std::vector<uint8_t> m_vLight, m_vPadded, m_vLow, m_vHigh;
	// rows with the new width already: four colors, and the darkest and the brightest around every pixel
	int m_aRingRow[RING];
	std::vector<int16_t> m_avRing[RING], m_avRange[RING];
};

#endif
