#include "eye_comfort.h"

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <algorithm>

void CEyeComfort::OnRender()
{
	if(!g_Config.m_FcEyeComfort || g_Config.m_FcEyeComfortStrength <= 0)
		return;

	// a warm amber over everything: blue goes down the most, red the least
	const float Strength = std::clamp(g_Config.m_FcEyeComfortStrength, 0, 100) / 100.0f;
	const float Alpha = 0.38f * Strength;

	const CScreenRect PrevScreen = Graphics()->GetScreen();
	Graphics()->MapScreen(CScreenRect(0.0f, 0.0f, 1.0f, 1.0f));
	Graphics()->TextureClear();
	Graphics()->BlendNormal();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0.62f, 0.36f, 0.08f, Alpha);
	IGraphics::CQuadItem Quad(0.0f, 0.0f, 1.0f, 1.0f);
	Graphics()->QuadsDrawTL(&Quad, 1);
	Graphics()->QuadsEnd();
	Graphics()->MapScreen(PrevScreen);
}
