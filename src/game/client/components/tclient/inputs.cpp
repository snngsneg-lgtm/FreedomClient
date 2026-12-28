/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "inputs.h"

#include <base/math.h>
#include <engine/shared/config.h>

#include <game/client/components/freedomclient/freedom_input.h>

#include <algorithm>
#include <cmath>

namespace
{
	float FastModeOffsetTicks()
	{
		return g_Config.m_TcFastInputAmount / 20.0f;
	}

	float BestModeOffsetTicks()
	{
		float Offset = g_Config.m_TcBestInputAmount / 100.0f;
		if(g_Config.m_TcBestInputSmoothing > 0)
			Offset *= 1.0f - (g_Config.m_TcBestInputSmoothing / 200.0f);
		if(g_Config.m_TcBestInputLatencyComp > 0)
			Offset *= 1.0f + (g_Config.m_TcBestInputLatencyComp / 100.0f);
		return Offset;
	}
} // namespace

bool TClientInputs::IsCloudMode()
{
	return g_Config.m_TcFastInput && g_Config.m_TcFastInputMode == TC_INPUT_MODE_CLOUD;
}

float TClientInputs::EffectiveOffsetTicks()
{
	if(!g_Config.m_TcFastInput)
		return 0.0f;

	switch(g_Config.m_TcFastInputMode)
	{
	case TC_INPUT_MODE_FAST: return FastModeOffsetTicks();
	case TC_INPUT_MODE_BEST: return BestModeOffsetTicks();
	case TC_INPUT_MODE_SAIKO: return g_Config.m_TcSaikoInputAmount / 100.0f;
	case TC_INPUT_MODE_DELTA: return g_Config.m_TcDeltaInputAmount / 100.0f;
	case TC_INPUT_MODE_F: return g_Config.m_TcFInputAmount / 1000.0f;
	case TC_INPUT_MODE_CLOUD: return g_Config.m_TcCloudInputAmount / 100.0f;
	case TC_INPUT_MODE_SAIKO_PLUS: return g_Config.m_TcSaikoPlusInputAmount / 100.0f;
	case TC_INPUT_MODE_MEOW: return g_Config.m_TcMeowInputAmount / 100.0f;
	case TC_INPUT_MODE_NEXT: return g_Config.m_TcNextInputAmount / 100.0f;
	case TC_INPUT_MODE_SNOW: return g_Config.m_TcSnowInputAmount / 100.0f;
	case TC_INPUT_MODE_OLD_FAST: return g_Config.m_TcOldFastInputAmount / 20.0f;
	case TC_INPUT_MODE_FREEDOM: return CFreedomInput::Amount();
	default: return 0.0f;
	}
}

float TClientInputs::OffsetTicksForOthers()
{
	if(IsCloudMode())
		return EffectiveOffsetTicks() > 0.0f ? 1.0f : 0.0f;
	return EffectiveOffsetTicks();
}

int TClientInputs::PredictionTicks(float OffsetTicks)
{
	if(OffsetTicks <= 0.0f)
		return 0;
	if(g_Config.m_TcFastInputMode == TC_INPUT_MODE_SAIKO_PLUS || g_Config.m_TcFastInputMode == TC_INPUT_MODE_NEXT)
		return (int)std::ceil(OffsetTicks + 1.0f);
	return (int)std::ceil(OffsetTicks);
}

int TClientInputs::PredictionTicksOthers(float OffsetTicks)
{
	if(g_Config.m_TcFastInputMode == TC_INPUT_MODE_SAIKO_PLUS || g_Config.m_TcFastInputMode == TC_INPUT_MODE_NEXT)
		return OffsetTicks <= 0.0f ? 0 : (int)std::ceil(OffsetTicks);
	return (int)std::ceil(OffsetTicks);
}

void TClientInputs::ApplyOffset(float OffsetTicks, int &Tick, float &Intra)
{
	if(OffsetTicks <= 0.0f)
		return;
	const int WholeTicks = (int)OffsetTicks;
	const float CombinedIntra = Intra + OffsetTicks - WholeTicks;
	const int CarryOverTicks = (int)CombinedIntra;
	Tick += WholeTicks + CarryOverTicks;
	Intra = CombinedIntra - CarryOverTicks;
}

float TClientInputs::BestInterpolationAmount(float Fraction, float DeltaLength, bool Enable)
{
	if(!Enable)
		return Fraction;
	const float T = std::clamp(Fraction, 0.0f, 1.0f);
	const float T2 = T * T;
	const float CubicT = 3.0f * T2 - 2.0f * T2 * T;
	switch(std::clamp(g_Config.m_TcBestInputInterpolation, 1, 3))
	{
	case 2:
		return CubicT;
	case 3:
		return mix(T, CubicT, std::clamp(DeltaLength / 1000.0f, 0.0f, 1.0f));
	default:
		return T;
	}
}

vec2 TClientInputs::BestInterpolate(vec2 PrevPos, vec2 CurPos, float Fraction, bool Enable)
{
	return mix(PrevPos, CurPos, BestInterpolationAmount(Fraction, length(CurPos - PrevPos), Enable));
}

bool TClientInputs::AnyOthers()
{
	if(!g_Config.m_TcFastInput)
		return false;
	switch(g_Config.m_TcFastInputMode)
	{
	case TC_INPUT_MODE_FAST: return g_Config.m_TcFastInputOthers != 0;
	case TC_INPUT_MODE_BEST: return g_Config.m_TcBestInputOthers != 0;
	case TC_INPUT_MODE_SAIKO: return g_Config.m_TcSaikoInputOthers != 0;
	case TC_INPUT_MODE_DELTA: return g_Config.m_TcDeltaInputOthers != 0;
	case TC_INPUT_MODE_F: return g_Config.m_TcFInputOthers != 0;
	case TC_INPUT_MODE_CLOUD: return g_Config.m_TcCloudInputOthers != 0;
	case TC_INPUT_MODE_SAIKO_PLUS: return g_Config.m_TcSaikoPlusInputOthers != 0;
	case TC_INPUT_MODE_MEOW: return g_Config.m_TcMeowInputOthers != 0;
	case TC_INPUT_MODE_NEXT: return g_Config.m_TcNextInputOthers != 0;
	case TC_INPUT_MODE_SNOW: return g_Config.m_TcSnowInputOthers != 0;
	case TC_INPUT_MODE_OLD_FAST: return g_Config.m_TcOldFastInputOthers != 0;
	case TC_INPUT_MODE_FREEDOM: return g_Config.m_FcFreedomInputOthers != 0;
	default: return false;
	}
}

bool TClientInputs::ImmediateOthers()
{
	// Meow is handled by CCloudInput with per-tick smoothing, like in MeowClient
	return g_Config.m_TcFastInputMode == TC_INPUT_MODE_BEST ||
	       g_Config.m_TcFastInputMode == TC_INPUT_MODE_SAIKO ||
	       g_Config.m_TcFastInputMode == TC_INPUT_MODE_SAIKO_PLUS ||
	       g_Config.m_TcFastInputMode == TC_INPUT_MODE_DELTA ||
	       g_Config.m_TcFastInputMode == TC_INPUT_MODE_NEXT;
}
