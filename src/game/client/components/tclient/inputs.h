/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_INPUTS_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_INPUTS_H

#include <base/vmath.h>

enum
{
	TC_INPUT_MODE_FAST = 1,
	TC_INPUT_MODE_BEST,
	TC_INPUT_MODE_SAIKO,
	TC_INPUT_MODE_DELTA,
	TC_INPUT_MODE_F,
	TC_INPUT_MODE_CLOUD,
	TC_INPUT_MODE_SAIKO_PLUS,
	TC_INPUT_MODE_MEOW,
	// Ported from MeowClient
	TC_INPUT_MODE_NEXT,
	TC_INPUT_MODE_SNOW,
	// Freedom: the fast input of TClient 10.8.2
	TC_INPUT_MODE_OLD_FAST,
	// Freedom: our own one, CFreedomInput
	TC_INPUT_MODE_FREEDOM,
};

namespace TClientInputs
{
	float EffectiveOffsetTicks();
	float OffsetTicksForOthers();
	int PredictionTicks(float OffsetTicks);
	int PredictionTicksOthers(float OffsetTicks);
	void ApplyOffset(float OffsetTicks, int &Tick, float &Intra);

	float BestInterpolationAmount(float Fraction, float DeltaLength, bool Enable);
	vec2 BestInterpolate(vec2 PrevPos, vec2 CurPos, float Fraction, bool Enable);
	bool AnyOthers();
	bool ImmediateOthers();
	bool IsCloudMode();
} // namespace TClientInputs

#endif
