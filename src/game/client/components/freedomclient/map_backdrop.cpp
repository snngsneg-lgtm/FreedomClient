#include "map_backdrop.h"

#include "picture_player.h"

#include <base/math.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>
#include <game/client/components/bestclient/media_decoder.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>

CMapBackdrop::CMapBackdrop() = default;
CMapBackdrop::~CMapBackdrop() = default;

void CMapBackdrop::OnInit()
{
	Storage()->CreateFolder(FOLDER, IStorage::TYPE_SAVE);
	UpdatePictures();
}

void CMapBackdrop::OnShutdown()
{
	UnloadPicture();
}

void CMapBackdrop::UnloadPicture()
{
	m_pPlayer = nullptr;
	for(CShownFrame &Frame : m_vFrames)
		Graphics()->UnloadTexture(&Frame.m_Texture);
	m_vFrames.clear();
	m_Frame = 0;
}

int CMapBackdrop::PictureScan(const char *pName, int IsDir, int StorageType, void *pUser)
{
	if(IsDir)
		return 0;
	const std::string Ext = MediaDecoder::ExtractExtensionLower(pName);
	for(const char *pExt : {"png", "jpg", "jpeg", "webp", "bmp", "gif", "apng"})
	{
		if(str_comp(Ext.c_str(), pExt) == 0 || (Ext.length() > 1 && Ext[0] == '.' && str_comp(Ext.c_str() + 1, pExt) == 0))
		{
			static_cast<std::vector<std::string> *>(pUser)->emplace_back(pName);
			break;
		}
	}
	return 0;
}

void CMapBackdrop::UpdatePictures()
{
	m_vPictures.clear();
	Storage()->ListDirectory(IStorage::TYPE_SAVE, FOLDER, PictureScan, &m_vPictures);
	std::sort(m_vPictures.begin(), m_vPictures.end(), [](const std::string &a, const std::string &b) { return str_comp_filenames(a.c_str(), b.c_str()) < 0; });
}

bool CMapBackdrop::IsActive() const
{
	if(g_Config.m_FcBgMode == MODE_GRADIENT)
		return true;
	return g_Config.m_FcBgMode == MODE_PICTURE && !m_vFrames.empty();
}

bool CMapBackdrop::HidesMapBackground() const
{
	return g_Config.m_FcBgHideMap && IsActive();
}

void CMapBackdrop::UpdatePicture()
{
	if(m_LoadedPicture != g_Config.m_FcBgPicture)
	{
		m_LoadedPicture = g_Config.m_FcBgPicture;
		m_Failed = false;
		UnloadPicture();
		if(!m_LoadedPicture.empty())
		{
			char aPath[IO_MAX_PATH_LENGTH];
			str_format(aPath, sizeof(aPath), "%s/%s", FOLDER, m_LoadedPicture.c_str());
			m_pPlayer = std::make_unique<CPicturePlayer>(Graphics(), Storage(), aPath, Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
		}
	}
	const float Now = LocalTime();
	if(!m_vFrames.empty() && m_FrameEnd > Now + m_vFrames[m_Frame].m_DurationMs / 1000.0f + 0.1f)
		m_FrameEnd = Now; // a rendered video has a time of its own
	const bool Due = m_vFrames.empty() || Now >= m_FrameEnd;
	const size_t LastFrame = m_Frame;
	if(m_pPlayer && m_pPlayer->Failed())
	{
		m_Failed = m_vFrames.empty();
		m_pPlayer = nullptr;
	}
	else if(m_pPlayer && (Due || m_pPlayer->KeepAll()))
	{
		if(std::optional<CPicturePlayer::CFrame> Frame = m_pPlayer->Next())
		{
			CShownFrame NewFrame;
			NewFrame.m_DurationMs = Frame->m_DurationMs;
			NewFrame.m_Texture = Graphics()->LoadTextureRawMove(Frame->m_Image, IGraphics::TEXLOAD_KEEP_SIZE, "map backdrop");
			m_PictureWidth = m_pPlayer->Width();
			m_PictureHeight = m_pPlayer->Height();
			if(m_pPlayer->KeepAll())
			{
				m_vFrames.push_back(NewFrame);
				if(Frame->m_Last)
					m_pPlayer = nullptr;
			}
			else
			{
				for(CShownFrame &OldFrame : m_vFrames)
					Graphics()->UnloadTexture(&OldFrame.m_Texture);
				m_vFrames.assign(1, NewFrame);
				m_FrameEnd = std::max(m_FrameEnd + NewFrame.m_DurationMs / 1000.0f, Now);
				return;
			}
			if(m_vFrames.size() == 1)
				m_FrameEnd = Now + NewFrame.m_DurationMs / 1000.0f;
		}
	}
	if(!Due || m_vFrames.size() < 2)
		return;
	// the next one of those that are here already, after the last one from the beginning
	if(m_Frame + 1 < m_vFrames.size())
		++m_Frame;
	else if(!m_pPlayer)
		m_Frame = 0;
	if(m_Frame != LastFrame)
		m_FrameEnd = std::max(m_FrameEnd + m_vFrames[m_Frame].m_DurationMs / 1000.0f, Now);
}

unsigned *CMapBackdrop::ColorConfig(int Index)
{
	unsigned *const apColors[MAX_COLORS] = {&g_Config.m_FcBgColor1, &g_Config.m_FcBgColor2, &g_Config.m_FcBgColor3, &g_Config.m_FcBgColor4, &g_Config.m_FcBgColor5};
	return apColors[std::clamp(Index, 0, MAX_COLORS - 1)];
}

void CMapBackdrop::RenderGradient(float x, float y, float w, float h)
{
	const int NumColors = std::clamp(g_Config.m_FcBgColors, MIN_COLORS, MAX_COLORS);
	ColorRGBA aColors[MAX_COLORS];
	for(int i = 0; i < NumColors; ++i)
		aColors[i] = color_cast<ColorRGBA>(ColorHSLA(*ColorConfig(i)));
	const float Time = g_Config.m_FcBgSpeed > 0 ? LocalTime() * g_Config.m_FcBgSpeed / 100.0f : 0.0f;
	const auto Mix = [&](float t) {
		t = std::clamp(t, 0.0f, 1.0f) * (NumColors - 1);
		const int Index = std::min((int)t, NumColors - 2);
		t -= Index;
		const ColorRGBA &From = aColors[Index], &To = aColors[Index + 1];
		return ColorRGBA(mix(From.r, To.r, t), mix(From.g, To.g, t), mix(From.b, To.b, t), 1.0f);
	};
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	if(g_Config.m_FcBgShape == SHAPE_RADIAL)
	{
		// rings around the middle, up to the corners; moving it breathes
		constexpr int Segments = 48;
		const int Rings = (NumColors - 1) * 3; // every color is on the edge of a ring
		const vec2 Center(x + w / 2.0f, y + h / 2.0f);
		const float Radius = std::sqrt(w * w + h * h) / 2.0f * (1.0f + 0.25f * std::sin(Time * 2.0f * pi / 6.0f));
		const float Outer = std::sqrt(w * w + h * h); // whatever the breathing leaves free
		for(int Ring = 0; Ring <= Rings; ++Ring)
		{
			const float r0 = Ring == Rings ? Radius : Radius * Ring / Rings;
			const float r1 = Ring == Rings ? Outer : Radius * (Ring + 1) / Rings;
			const ColorRGBA c0 = Mix(Ring / (float)Rings), c1 = Mix((Ring + 1) / (float)Rings);
			for(int i = 0; i < Segments; ++i)
			{
				const float a0 = i * 2.0f * pi / Segments, a1 = (i + 1) * 2.0f * pi / Segments;
				const vec2 d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
				Graphics()->SetColor4(c0, c0, c1, c1);
				const IGraphics::CFreeformItem Item(Center.x + d0.x * r0, Center.y + d0.y * r0, Center.x + d1.x * r0, Center.y + d1.y * r0,
					Center.x + d0.x * r1, Center.y + d0.y * r1, Center.x + d1.x * r1, Center.y + d1.y * r1);
				Graphics()->QuadsDrawFreeform(&Item, 1);
			}
		}
	}
	else
	{
		// from the first color to the last one in this direction (0: down); moving it turns.
		// Stripes across the direction, from one color to the next, longer than the area
		const float Angle = (g_Config.m_FcBgAngle + Time * 30.0f) * pi / 180.0f;
		const vec2 Dir(std::sin(Angle), std::cos(Angle));
		const float Reach = absolute(Dir.x) * w / 2.0f + absolute(Dir.y) * h / 2.0f;
		const vec2 Center(x + w / 2.0f, y + h / 2.0f);
		const vec2 Across = vec2(Dir.y, -Dir.x) * std::sqrt(w * w + h * h);
		for(int i = 0; i < NumColors - 1; ++i)
		{
			// the outer ones reach a bit further, so that nothing stays free because of rounding
			const float t0 = i / (float)(NumColors - 1), t1 = (i + 1) / (float)(NumColors - 1);
			const vec2 p0 = Center + Dir * Reach * ((t0 * 2.0f - 1.0f) * (i == 0 ? 1.01f : 1.0f));
			const vec2 p1 = Center + Dir * Reach * ((t1 * 2.0f - 1.0f) * (i == NumColors - 2 ? 1.01f : 1.0f));
			Graphics()->SetColor4(aColors[i], aColors[i], aColors[i + 1], aColors[i + 1]);
			const IGraphics::CFreeformItem Item(p0.x - Across.x, p0.y - Across.y, p0.x + Across.x, p0.y + Across.y,
				p1.x - Across.x, p1.y - Across.y, p1.x + Across.x, p1.y + Across.y);
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
	}
	Graphics()->QuadsEnd();
}

void CMapBackdrop::DrawPicture(vec2 Pos, vec2 Size, vec2 UvFrom, vec2 UvTo, bool Repeat)
{
	if(m_Frame >= m_vFrames.size())
		return;
	const float Light = 1.0f - std::clamp(g_Config.m_FcBgDim, 0, 100) / 100.0f;
	if(Repeat)
		Graphics()->WrapNormal();
	else
		Graphics()->WrapClamp();
	Graphics()->TextureSet(m_vFrames[m_Frame].m_Texture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Light, Light, Light, 1.0f);
	Graphics()->QuadsSetSubset(UvFrom.x, UvFrom.y, UvTo.x, UvTo.y);
	const IGraphics::CQuadItem Quad(Pos.x, Pos.y, Size.x, Size.y);
	Graphics()->QuadsDrawTL(&Quad, 1);
	Graphics()->QuadsEnd();
	Graphics()->WrapNormal();
}

void CMapBackdrop::RenderPicture(float x, float y, float w, float h, int Fit, vec2 Look, float Zoom)
{
	if(m_PictureWidth <= 0 || m_PictureHeight <= 0)
		return;
	const vec2 Area(w, h);
	const vec2 Center = vec2(x, y) + Area / 2.0f;
	const vec2 Picture(m_PictureWidth, m_PictureHeight);
	const vec2 Original = Picture * (h / std::max(1, Graphics()->ScreenHeight())); // one pixel of the picture is one of the screen
	const float Move = std::clamp(g_Config.m_FcBgParallax, 0, 100) / 100.0f * 0.35f;
	const vec2 Away = Move > 0.0f ? vec2(0.5f - std::clamp(Look.x, 0.0f, 1.0f), 0.5f - std::clamp(Look.y, 0.0f, 1.0f)) : vec2(0.0f, 0.0f);

	if(Fit == FIT_FILL || Fit == FIT_STRETCH)
	{
		// there is always something of the picture everywhere: a part of it is kept back for the movement, and it never gets smaller than the area
		vec2 Size = Area;
		if(Fit == FIT_FILL)
			Size = Picture * std::max(w / Picture.x, h / Picture.y);
		Size /= 1.0f - Move;
		const vec2 Offset = (Size - Area) * Away;
		Size *= std::max(Zoom, 1.0f);
		DrawPicture(Center + Offset - Size / 2.0f, Size, vec2(0.0f, 0.0f), vec2(1.0f, 1.0f), false);
		return;
	}
	const vec2 Middle = Center + Area * Move * Away;
	if(Fit == FIT_TILE)
	{
		const vec2 Size = Original * Zoom;
		const vec2 From = (vec2(x, y) - (Middle - Size / 2.0f)) / Size;
		DrawPicture(vec2(x, y), Area, From, From + Area / Size, true);
		return;
	}
	const vec2 Size = (Fit == FIT_CENTER ? Original : Picture * std::min(w / Picture.x, h / Picture.y)) * Zoom;
	DrawPicture(Middle - Size / 2.0f, Size, vec2(0.0f, 0.0f), vec2(1.0f, 1.0f), false);
}

// the picture covers the whole map, the window shows the part of it where the camera is
void CMapBackdrop::RenderPictureOnMap(float w, float h)
{
	if(m_PictureWidth <= 0 || m_PictureHeight <= 0)
		return;
	const vec2 Picture(m_PictureWidth, m_PictureHeight);
	const vec2 MapSize(std::max(1, Collision()->GetWidth()) * 32.0f, std::max(1, Collision()->GetHeight()) * 32.0f);
	vec2 View;
	Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), GameClient()->m_Camera.m_Zoom, &View.x, &View.y);
	const vec2 Size = Picture * std::max(MapSize.x / Picture.x, MapSize.y / Picture.y);
	const vec2 From = (GameClient()->m_Camera.m_Center - View / 2.0f - (MapSize - Size) / 2.0f) / Size;
	DrawPicture(vec2(0.0f, 0.0f), vec2(w, h), From, From + View / Size, false);
}

void CMapBackdrop::RenderPreview(float x, float y, float w, float h)
{
	if(g_Config.m_FcBgMode == MODE_PICTURE)
	{
		UpdatePicture();
		if(m_vFrames.empty())
			Graphics()->DrawRect(x, y, w, h, ColorRGBA(0.0f, 0.0f, 0.0f, 0.4f), IGraphics::CORNER_ALL, 5.0f);
		else
			RenderPicture(x, y, w, h, g_Config.m_FcBgFit == FIT_SPAN ? (int)FIT_FILL : g_Config.m_FcBgFit, vec2(0.5f, 0.5f), 1.0f);
	}
	else if(g_Config.m_FcBgMode == MODE_GRADIENT)
		RenderGradient(x, y, w, h);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
}

void CMapBackdrop::OnRender()
{
	if(g_Config.m_FcBgMode == MODE_OFF)
	{
		if(!m_LoadedPicture.empty())
		{
			UnloadPicture();
			m_LoadedPicture.clear();
		}
		return;
	}
	if(g_Config.m_FcBgMode == MODE_PICTURE)
		UpdatePicture();
	if((Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK) || !IsActive())
		return;

	const CScreenRect PreviousScreen = Graphics()->GetScreen();
	const float Aspect = Graphics()->ScreenWidth() / (float)std::max(1, Graphics()->ScreenHeight());
	Graphics()->MapScreen(CScreenRect(0.0f, 0.0f, Aspect, 1.0f));
	Graphics()->BlendNormal();
	if(g_Config.m_FcBgMode == MODE_GRADIENT)
		RenderGradient(0.0f, 0.0f, Aspect, 1.0f);
	else if(g_Config.m_FcBgFit == FIT_SPAN)
		RenderPictureOnMap(Aspect, 1.0f);
	else
	{
		// zooming out further than usual makes the picture bigger
		const float Usual = CCamera::ZoomStepsToValue(g_Config.m_ClDefaultZoom - 10);
		const float Zoom = std::pow(std::max(GameClient()->m_Camera.m_Zoom, 0.01f) / Usual, g_Config.m_FcBgZoom / 100.0f);
		// where on the map the camera is decides which part of the picture is seen
		const vec2 MapSize(std::max(1, Collision()->GetWidth()) * 32.0f, std::max(1, Collision()->GetHeight()) * 32.0f);
		RenderPicture(0.0f, 0.0f, Aspect, 1.0f, g_Config.m_FcBgFit, GameClient()->m_Camera.m_Center / MapSize, Zoom);
	}
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	Graphics()->MapScreen(PreviousScreen);
}
