#include "frame_blur.h"

#include <base/time.h>

#include <engine/client.h>
#include <engine/shared/config.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

// The picture is remembered at most this often: at very high frame rates the steps between two pictures
// get smaller than what 8 bits per color can hold, and the traces would never fade out completely.
static constexpr float HISTORY_INTERVAL = 1.0f / 125.0f;

int CFrameBlur::Strength() const
{
	if(m_Layer == LAYER_BACKGROUND)
		return g_Config.m_FcBgSmooth ? g_Config.m_FcBgSmoothStrength : 0;
	return g_Config.m_FcMotionBlur ? g_Config.m_FcMotionBlurStrength : 0;
}

void CFrameBlur::Free()
{
	if(m_History.IsValid())
		Graphics()->UnloadTexture(&m_History);
	m_HistoryValid = false;
	m_Width = m_Height = 0;
}

void CFrameBlur::OnShutdown()
{
	Free();
}

void CFrameBlur::OnWindowResize()
{
	Free();
}

void CFrameBlur::OnRender()
{
	const int Percent = Strength();
	if(Percent <= 0 || (Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK))
	{
		if(m_History.IsValid())
			Free();
		return;
	}

	const int Width = Graphics()->ScreenWidth();
	const int Height = Graphics()->ScreenHeight();
	if(Width <= 0 || Height <= 0)
		return;
	if(!m_History.IsValid() || Width != m_Width || Height != m_Height)
	{
		Free();
		CImageInfo Image;
		Image.m_Width = Width;
		Image.m_Height = Height;
		Image.m_Format = CImageInfo::FORMAT_RGBA;
		Image.m_pData = static_cast<uint8_t *>(calloc((size_t)Width * Height, 4));
		if(!Image.m_pData)
			return;
		m_History = Graphics()->LoadTextureRawMove(Image, IGraphics::TEXLOAD_FRAME_COPY, "freedom_frame_blur");
		m_Width = Width;
		m_Height = Height;
	}

	// the time of the video while a demo is rendered to one
	const int64_t Now = time();
	const float Age = (Now - m_HistoryTime) / (float)time_freq();
	if(m_HistoryValid && (Age < 0.0f || Age > 0.3f))
		m_HistoryValid = false; // jumped in the demo, or the game stood still

	if(m_HistoryValid)
	{
		// how much of the old picture is left after 1/60 s, the same look at every frame rate
		const float Left60 = 0.88f * std::pow(std::clamp(Percent, 0, 100) / 100.0f, 1.2f);
		const float Alpha = std::pow(Left60, Age * 60.0f);
		const CScreenRect PreviousScreen = Graphics()->GetScreen();
		Graphics()->MapScreen(CScreenRect(0.0f, 0.0f, 1.0f, 1.0f));
		Graphics()->BlendNormal();
		Graphics()->WrapClamp();
		Graphics()->TextureSet(m_History);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
		if(Graphics()->IsFrameCopyBottomUp())
			Graphics()->QuadsSetSubset(0.0f, 1.0f, 1.0f, 0.0f);
		else
			Graphics()->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
		IGraphics::CQuadItem Quad(0.0f, 0.0f, 1.0f, 1.0f);
		Graphics()->QuadsDrawTL(&Quad, 1);
		Graphics()->QuadsEnd();
		Graphics()->WrapNormal();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		Graphics()->MapScreen(PreviousScreen);
	}
	if(!m_HistoryValid || Age >= HISTORY_INTERVAL)
	{
		Graphics()->CopyFrameToTexture(m_History);
		m_HistoryValid = true;
		m_HistoryTime = Now;
	}
}
