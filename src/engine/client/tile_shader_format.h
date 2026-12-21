#ifndef ENGINE_CLIENT_TILE_SHADER_FORMAT_H
#define ENGINE_CLIENT_TILE_SHADER_FORMAT_H

#include <base/str.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_set>

// Freedom: the texture coordinates of the map tiles reach the tile shaders in one of two forms:
// - 4 bytes read as integers (uvec4), what DDNet's shaders expect (also a Steam DDNet folder)
// - 4 floats (vec4), what the shaders of Freedom Client 2.02 and older expect
// The updater only replaces the client binary, and people copy it into other DDNet folders, so the
// client looks at the tile shader that is actually there and fills the tile buffer to match it.
namespace TileShaderFormat
{
// GLSL source: the textured tile input declared as uvec4
inline bool GlslUsesBytes(const void *pData, size_t Size)
{
	const char *pText = static_cast<const char *>(pData);
	static const char s_aNeedle[] = "uvec4 inVertexTexCoord";
	const size_t NeedleLength = sizeof(s_aNeedle) - 1;
	for(size_t i = 0; i + NeedleLength <= Size; ++i)
	{
		if(std::memcmp(pText + i, s_aNeedle, NeedleLength) == 0)
			return true;
	}
	return false;
}

// SPIR-V of the textured tile vertex shader: the only 4 component unsigned integer vector in it is
// the texture coordinate input (positions and outputs are floats)
inline bool SpirvUsesBytes(const void *pData, size_t Size)
{
	if(Size < 20 || Size % 4 != 0)
		return true;
	const uint8_t *pBytes = static_cast<const uint8_t *>(pData);
	const auto Word = [&](size_t Index) {
		uint32_t Value;
		std::memcpy(&Value, pBytes + Index * 4, 4);
		return Value;
	};
	if(Word(0) != 0x07230203) // the magic number (little endian, what glslang writes)
		return true;
	const size_t NumWords = Size / 4;
	std::unordered_set<uint32_t> UnsignedInts;
	for(size_t i = 5; i < NumWords;)
	{
		const uint32_t Instruction = Word(i);
		const uint32_t Count = Instruction >> 16;
		const uint32_t OpCode = Instruction & 0xffff;
		if(Count == 0 || i + Count > NumWords)
			break;
		if(OpCode == 21 && Count >= 4 && Word(i + 3) == 0) // OpTypeInt id width signedness
			UnsignedInts.insert(Word(i + 1));
		else if(OpCode == 23 && Count >= 4 && Word(i + 3) == 4 && UnsignedInts.count(Word(i + 2))) // OpTypeVector id component count
			return true;
		i += Count;
	}
	return false;
}
}

#endif
