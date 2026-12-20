#include "custom_eyes.h"

#include <base/io.h>
#include <base/log.h>
#include <base/math.h>
#include <base/secure.h>
#include <base/str.h>

#include <engine/gfx/image_manipulation.h>
#include <engine/image.h>
#include <engine/shared/compression.h>
#include <engine/shared/config.h>
#include <engine/shared/json.h>
#include <engine/shared/jsonwriter.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>

#include <zlib.h>

static constexpr const char *CUSTOM_EYES_FILE = "freedom_eyes.json";
static constexpr const char *CUSTOM_EYES_PRESETS_FILE = "freedom_eyes_presets.json";
static constexpr float COORD_SCALE = 10000.0f; // coordinates are stored as integers

int CCustomEyes::SlotOfSkinEye(int SkinEye)
{
	// the skin eyes: normal, angry, pain, happy, dead, surprise
	static const int s_aSlots[NUM_SKIN_EYES] = {SLOT_NORMAL, SLOT_ANGRY, SLOT_PAIN, SLOT_HAPPY, SLOT_NORMAL, SLOT_SURPRISE};
	return s_aSlots[std::clamp(SkinEye, 0, NUM_SKIN_EYES - 1)];
}

const std::vector<CCustomEyes::SShape> &CCustomEyes::EffectiveShapes(int Slot) const
{
	// an empty blink shows the normal eyes squashed, not the normal shapes: nothing to edit there
	if(Slot != SLOT_NORMAL && Slot != SLOT_BLINK && m_Design.m_avShapes[Slot].empty())
		return m_Design.m_avShapes[SLOT_NORMAL];
	return m_Design.m_avShapes[Slot];
}

void CCustomEyes::Changed(int Slot)
{
	m_aDirty[Slot] = true;
	m_Unsaved = true;
	m_AppliedPreset = -1;
}

void CCustomEyes::SetOverSkin(bool OverSkin)
{
	if(m_Design.m_OverSkin == OverSkin)
		return;
	m_Design.m_OverSkin = OverSkin;
	m_Unsaved = true;
	m_AppliedPreset = -1;
}

void CCustomEyes::SetDesign(const SDesign &Design)
{
	m_Design = Design;
	for(int Slot = 0; Slot < NUM_SLOTS; ++Slot)
		Changed(Slot);
}

void CCustomEyes::UpdateRender()
{
	const bool ShowDrawn = g_Config.m_FcCustomEyes && m_AnyDrawn;
	for(int Dummy = 0; Dummy < 2; ++Dummy)
	{
		SCustomEyesRender &Render = m_aRender[Dummy];
		const bool Active = Dummy == 0 || g_Config.m_FcCustomEyesDummy;
		for(int SkinEye = 0; SkinEye < NUM_SKIN_EYES; ++SkinEye)
		{
			const int Slot = SlotOfSkinEye(SkinEye);
			Render.m_aTextures[SkinEye] = Active && ShowDrawn ?
				(m_aSlotTextures[Slot].IsValid() ? m_aSlotTextures[Slot] : m_aSlotTextures[SLOT_NORMAL]) :
				IGraphics::CTextureHandle();
		}
		Render.m_BlinkTexture = Active && ShowDrawn ? m_aSlotTextures[SLOT_BLINK] : IGraphics::CTextureHandle();
		Render.m_OverSkin = m_Design.m_OverSkin;
		Render.m_Static = Active && g_Config.m_FcCustomEyesStatic;
	}
	for(int SkinEye = 0; SkinEye < NUM_SKIN_EYES; ++SkinEye)
	{
		const int Slot = SlotOfSkinEye(SkinEye);
		m_EditorRender.m_aTextures[SkinEye] = m_aSlotTextures[Slot].IsValid() ? m_aSlotTextures[Slot] : m_aSlotTextures[SLOT_NORMAL];
	}
	m_EditorRender.m_BlinkTexture = m_aSlotTextures[SLOT_BLINK];
	m_EditorRender.m_OverSkin = m_Design.m_OverSkin;
	m_EditorRender.m_Static = g_Config.m_FcCustomEyesStatic;
}

void CCustomEyes::OnInit()
{
	Load();
	LoadPresets();
	for(bool &Dirty : m_aDirty)
		Dirty = true;
	RebuildTextures();
	m_Unsaved = false;
	m_AppliedPreset = -1;
}

void CCustomEyes::OnRender()
{
	RebuildTextures();

	// your own tees everywhere (the game, the emote wheel, the scoreboard, the HUD, the chat...):
	// their stored render info points to your eyes; the skin refresh resets it, so every frame
	for(auto &ClientData : GameClient()->m_aClients)
		ClientData.m_RenderInfo.m_pCustomEyes = nullptr;
	const int MainId = GameClient()->m_aLocalIds[0];
	if(MainId >= 0 && MainId < MAX_CLIENTS)
		GameClient()->m_aClients[MainId].m_RenderInfo.m_pCustomEyes = &m_aRender[0];
	const int DummyId = GameClient()->m_aLocalIds[1];
	if(Client()->DummyConnected() && DummyId >= 0 && DummyId < MAX_CLIENTS)
		GameClient()->m_aClients[DummyId].m_RenderInfo.m_pCustomEyes = &m_aRender[1];
}

void CCustomEyes::OnShutdown()
{
	if(m_Unsaved)
		Save();
}

void CCustomEyes::RebuildTextures()
{
	// the options can change any time: the render states follow them
	UpdateRender();
	bool Rebuilt = false;
	for(int Slot = 0; Slot < NUM_SLOTS; ++Slot)
	{
		if(!m_aDirty[Slot])
			continue;
		m_aDirty[Slot] = false;
		Rebuilt = true;
		Graphics()->UnloadTexture(&m_aSlotTextures[Slot]);
		CImageInfo Image;
		// an emote whose eyes were erased to nothing has no texture: it shows the normal eyes
		if(!m_Design.m_avShapes[Slot].empty() && Rasterize(m_Design.m_avShapes[Slot], TEXTURE_SIZE, Image))
			m_aSlotTextures[Slot] = Graphics()->LoadTextureRawMove(Image, 0, "freedom_custom_eyes");
	}
	if(!Rebuilt)
		return;

	m_AnyDrawn = false;
	for(int SkinEye = 0; SkinEye < NUM_SKIN_EYES; ++SkinEye)
	{
		const int Slot = SlotOfSkinEye(SkinEye);
		const IGraphics::CTextureHandle EyeTexture = m_aSlotTextures[Slot].IsValid() ? m_aSlotTextures[Slot] : m_aSlotTextures[SLOT_NORMAL];
		m_AnyDrawn |= EyeTexture.IsValid();
	}
	m_AnyDrawn |= m_aSlotTextures[SLOT_BLINK].IsValid();
	UpdateRender();
}

static float SegmentDistance(vec2 P, vec2 A, vec2 B)
{
	const vec2 AB = B - A;
	const float LengthSquared = dot(AB, AB);
	const float T = LengthSquared > 1e-9f ? std::clamp(dot(P - A, AB) / LengthSquared, 0.0f, 1.0f) : 0.0f;
	return length(P - (A + AB * T));
}

bool CCustomEyes::Rasterize(const std::vector<SShape> &vShapes, int Size, CImageInfo &Image)
{
	std::vector<float> vPremultiplied((size_t)Size * Size * 4, 0.0f);
	std::vector<float> vCoverage((size_t)Size * Size, 0.0f);

	for(const SShape &Shape : vShapes)
	{
		if(Shape.m_vPoints.empty())
			continue;

		// the coverage of the shape (anti-aliased), then it is blended in at once: a stroke does not
		// get darker where its segments overlap
		int MinX = Size, MinY = Size, MaxX = -1, MaxY = -1;
		const auto Area = [&](vec2 From, vec2 To, int &x0, int &y0, int &x1, int &y1) {
			x0 = std::clamp((int)std::floor(From.x), 0, Size - 1);
			y0 = std::clamp((int)std::floor(From.y), 0, Size - 1);
			x1 = std::clamp((int)std::ceil(To.x), 0, Size - 1);
			y1 = std::clamp((int)std::ceil(To.y), 0, Size - 1);
			MinX = std::min(MinX, x0);
			MinY = std::min(MinY, y0);
			MaxX = std::max(MaxX, x1);
			MaxY = std::max(MaxY, y1);
		};

		if(Shape.m_Type == SHAPE_DOT)
		{
			const vec2 Center = Shape.m_vPoints[0] * (float)Size;
			const vec2 Radius = vec2(std::max(Shape.m_Radius.x * Size, 0.5f), std::max(Shape.m_Radius.y * Size, 0.5f));
			int x0, y0, x1, y1;
			Area(Center - Radius - vec2(2.0f, 2.0f), Center + Radius + vec2(2.0f, 2.0f), x0, y0, x1, y1);
			for(int y = y0; y <= y1; ++y)
			{
				for(int x = x0; x <= x1; ++x)
				{
					// distance to the ellipse, a good approximation for any proportions
					const vec2 Q = vec2(x + 0.5f, y + 0.5f) - Center;
					const float K0 = length(vec2(Q.x / Radius.x, Q.y / Radius.y));
					const float K1 = length(vec2(Q.x / (Radius.x * Radius.x), Q.y / (Radius.y * Radius.y)));
					const float Distance = K1 > 1e-9f ? K0 * (K0 - 1.0f) / K1 : -std::min(Radius.x, Radius.y);
					vCoverage[(size_t)y * Size + x] = std::clamp(0.5f - Distance, 0.0f, 1.0f);
				}
			}
		}
		else
		{
			const float Radius = std::max(Shape.m_Size * Size * 0.5f, 0.5f);
			const size_t NumSegments = std::max<size_t>(Shape.m_vPoints.size() - 1, 1);
			for(size_t i = 0; i < NumSegments; ++i)
			{
				const vec2 A = Shape.m_vPoints[i] * (float)Size;
				const vec2 B = Shape.m_vPoints[std::min(i + 1, Shape.m_vPoints.size() - 1)] * (float)Size;
				int x0, y0, x1, y1;
				Area(vec2(std::min(A.x, B.x), std::min(A.y, B.y)) - vec2(Radius + 2.0f, Radius + 2.0f), vec2(std::max(A.x, B.x), std::max(A.y, B.y)) + vec2(Radius + 2.0f, Radius + 2.0f), x0, y0, x1, y1);
				for(int y = y0; y <= y1; ++y)
				{
					for(int x = x0; x <= x1; ++x)
					{
						const float Coverage = std::clamp(Radius - SegmentDistance(vec2(x + 0.5f, y + 0.5f), A, B) + 0.5f, 0.0f, 1.0f);
						float &Current = vCoverage[(size_t)y * Size + x];
						Current = std::max(Current, Coverage);
					}
				}
			}
		}

		for(int y = MinY; y <= MaxY; ++y)
		{
			for(int x = MinX; x <= MaxX; ++x)
			{
				float &Coverage = vCoverage[(size_t)y * Size + x];
				if(Coverage <= 0.0f)
					continue;
				float *pPixel = &vPremultiplied[((size_t)y * Size + x) * 4];
				if(Shape.m_Erase)
				{
					const float Keep = 1.0f - Coverage;
					for(int c = 0; c < 4; ++c)
						pPixel[c] *= Keep;
				}
				else
				{
					const float Alpha = Coverage * Shape.m_Color.a;
					pPixel[0] = Shape.m_Color.r * Alpha + pPixel[0] * (1.0f - Alpha);
					pPixel[1] = Shape.m_Color.g * Alpha + pPixel[1] * (1.0f - Alpha);
					pPixel[2] = Shape.m_Color.b * Alpha + pPixel[2] * (1.0f - Alpha);
					pPixel[3] = Alpha + pPixel[3] * (1.0f - Alpha);
				}
				Coverage = 0.0f;
			}
		}
	}

	// nothing that can be seen: no texture at all
	bool Visible = false;
	for(size_t i = 0; i < (size_t)Size * Size && !Visible; ++i)
		Visible = vPremultiplied[i * 4 + 3] > 4.0f / 255.0f;
	if(!Visible)
		return false;

	Image.m_Width = Size;
	Image.m_Height = Size;
	Image.m_Format = CImageInfo::FORMAT_RGBA;
	Image.Allocate();
	for(size_t i = 0; i < (size_t)Size * Size; ++i)
	{
		const float *pPixel = &vPremultiplied[i * 4];
		const float Alpha = std::clamp(pPixel[3], 0.0f, 1.0f);
		uint8_t *pOut = &Image.m_pData[i * 4];
		for(int c = 0; c < 3; ++c)
			pOut[c] = Alpha > 1e-4f ? (uint8_t)std::clamp(std::round(pPixel[c] / Alpha * 255.0f), 0.0f, 255.0f) : 0;
		pOut[3] = (uint8_t)std::round(Alpha * 255.0f);
	}
	// the transparent pixels take the color of their neighbours: no dark seams with texture filtering
	DilateImage(Image);
	return true;
}

// ---- presets ----

static const char gs_aPresetCodeChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

static bool IsPresetCodeChar(char Character)
{
	return (Character >= 'A' && Character <= 'Z') || (Character >= 'a' && Character <= 'z') || (Character >= '0' && Character <= '9');
}

static bool IsValidPresetCode(const char *pCode)
{
	for(int i = 0; i < CCustomEyes::PRESET_CODE_LENGTH; ++i)
	{
		if(!IsPresetCodeChar(pCode[i]))
			return false;
	}
	return pCode[CCustomEyes::PRESET_CODE_LENGTH] == '\0';
}

void CCustomEyes::MakeUniqueCode(char *pCode) const
{
	do
	{
		int Length = 0;
		while(Length < PRESET_CODE_LENGTH)
		{
			unsigned char aBytes[32];
			secure_random_fill(aBytes, sizeof(aBytes));
			for(const unsigned char Byte : aBytes)
			{
				// 248 = 4 * 62: every letter and digit is equally likely
				if(Byte < 248 && Length < PRESET_CODE_LENGTH)
					pCode[Length++] = gs_aPresetCodeChars[Byte % 62];
			}
		}
		pCode[PRESET_CODE_LENGTH] = '\0';
	} while(FindPreset(pCode) >= 0);
}

bool CCustomEyes::IsShareCode(const char *pText)
{
	return pText != nullptr && IsValidPresetCode(pText);
}

bool CCustomEyes::SetPresetCode(int Index, const char *pCode)
{
	if(Index < 0 || Index >= (int)m_vPresets.size() || !IsValidPresetCode(pCode))
		return false;
	if(str_comp(m_vPresets[Index].m_aCode, pCode) == 0)
		return true;
	if(FindPreset(pCode) >= 0)
		return false;
	str_copy(m_vPresets[Index].m_aCode, pCode);
	SavePresets();
	return true;
}

int CCustomEyes::FindPreset(const char *pCode) const
{
	for(size_t i = 0; i < m_vPresets.size(); ++i)
	{
		if(str_comp(m_vPresets[i].m_aCode, pCode) == 0)
			return (int)i;
	}
	return -1;
}

std::string CCustomEyes::NumberedName(const char *pRussianBase, const char *pEnglishBase) const
{
	const bool Russian = str_find_nocase(g_Config.m_ClLanguagefile, "russian") != nullptr;
	// "<base> N" with the first number not taken yet
	for(int Number = 1;; ++Number)
	{
		char aName[64];
		str_format(aName, sizeof(aName), "%s %d", Russian ? pRussianBase : pEnglishBase, Number);
		const bool Taken = std::any_of(m_vPresets.begin(), m_vPresets.end(), [&](const SPreset &Other) { return Other.m_Name == aName; });
		if(!Taken)
			return aName;
	}
}

int CCustomEyes::AddPresetWith(const SDesign &Design, const std::string &Name, const char *pCode)
{
	SPreset Preset;
	Preset.m_Name = Name;
	Preset.m_Design = Design;
	if(pCode != nullptr && IsValidPresetCode(pCode) && FindPreset(pCode) < 0)
		str_copy(Preset.m_aCode, pCode);
	else
		MakeUniqueCode(Preset.m_aCode);
	m_vPresets.push_back(std::move(Preset));
	SavePresets();
	return (int)m_vPresets.size() - 1;
}

int CCustomEyes::AddPreset()
{
	const int Index = AddPresetWith(m_Design, NumberedName("Глаза", "Eyes"));
	m_AppliedPreset = Index; // these are the eyes you wear
	return Index;
}

int CCustomEyes::AddRandomPreset()
{
	SDesign Design;
	RandomDesign(Design);
	return AddPresetWith(Design, NumberedName("Случайные", "Random"));
}

// ---- random eyes: every value comes from a fresh secure seed, so no two are alike ----

void CCustomEyes::RandomDesign(SDesign &Design)
{
	uint32_t aSeed[8];
	secure_random_fill(aSeed, sizeof(aSeed));
	std::seed_seq SeedSequence(std::begin(aSeed), std::end(aSeed));
	std::mt19937 Random(SeedSequence);
	const auto Rand = [&](float Min, float Max) { return std::uniform_real_distribution<float>(Min, Max)(Random); };
	const auto Chance = [&](float Probability) { return Rand(0.0f, 1.0f) < Probability; };
	const auto Hsl = [](float Hue, float Saturation, float Lightness, float Alpha) {
		return color_cast<ColorRGBA>(ColorHSLA(Hue - std::floor(Hue), std::clamp(Saturation, 0.0f, 1.0f), std::clamp(Lightness, 0.0f, 1.0f), Alpha));
	};
	const auto Dot = [](vec2 Center, vec2 Radius, ColorRGBA Color) {
		SShape Shape;
		Shape.m_Type = SHAPE_DOT;
		Shape.m_vPoints = {Center};
		Shape.m_Radius = vec2(std::max(Radius.x, 0.004f), std::max(Radius.y, 0.004f));
		Shape.m_Color = Color;
		return Shape;
	};
	const auto Path = [](std::vector<vec2> vPoints, float Size, ColorRGBA Color, bool Erase) {
		SShape Shape;
		Shape.m_Type = vPoints.size() == 2 ? SHAPE_LINE : SHAPE_STROKE;
		Shape.m_vPoints = std::move(vPoints);
		Shape.m_Size = Size;
		Shape.m_Color = Color;
		Shape.m_Erase = Erase;
		return Shape;
	};
	// a smooth curve through the middle of a quadratic bezier, as a stroke
	const auto Curve = [&](vec2 From, vec2 Control, vec2 To, float Size, ColorRGBA Color) {
		std::vector<vec2> vPoints;
		for(int i = 0; i <= 12; ++i)
		{
			const float T = i / 12.0f;
			vPoints.push_back(From * ((1.0f - T) * (1.0f - T)) + Control * (2.0f * (1.0f - T) * T) + To * (T * T));
		}
		return Path(std::move(vPoints), Size, Color, false);
	};

	// the eye: its size, the outline, where it sits. It stays left of the middle of the face (0.6875
	// in the texture), else it would touch its mirror; surprised eyes are 15% bigger.
	const float Rx = Rand(0.09f, 0.17f);
	const float Ry = Rx * Rand(0.95f, 1.6f);
	const vec2 Radius = vec2(Rx, Ry);
	const float OutlineWidth = Chance(0.75f) ? Rand(0.015f, 0.035f) : 0.0f;
	const float MaxX = 0.6875f - Rx * 1.15f - OutlineWidth - Rand(0.01f, 0.05f);
	const vec2 Center = vec2(Rand(std::max(0.26f, MaxX - 0.12f), MaxX), Rand(0.42f, 0.6f));

	// the colors
	const float Hue = Rand(0.0f, 1.0f);
	const float Saturation = Rand(0.55f, 1.0f);
	const float Lightness = Rand(0.35f, 0.6f);
	const ColorRGBA Iris = Hsl(Hue, Saturation, Lightness, 1.0f);
	const ColorRGBA IrisLight = Hsl(Hue + Rand(-0.06f, 0.06f), Saturation, std::min(Lightness + Rand(0.15f, 0.3f), 0.9f), 1.0f);
	const ColorRGBA Dark = Chance(0.7f) ? Hsl(Rand(0.0f, 1.0f), Rand(0.0f, 0.3f), Rand(0.02f, 0.1f), 1.0f) : Hsl(Hue, Rand(0.4f, 0.8f), Rand(0.08f, 0.18f), 1.0f);
	const ColorRGBA Sclera = Chance(0.8f) ? Hsl(Rand(0.0f, 1.0f), Rand(0.0f, 0.35f), Rand(0.9f, 1.0f), 1.0f) : Hsl(Hue + 0.5f, Rand(0.3f, 0.7f), Rand(0.72f, 0.88f), 1.0f);
	const ColorRGBA Pupil = Hsl(Rand(0.0f, 1.0f), Rand(0.0f, 0.4f), Rand(0.0f, 0.07f), 1.0f);
	const ColorRGBA Solid = Chance(0.5f) ? Iris : Dark;
	const ColorRGBA CatColor = Hsl(Rand(0.08f, 0.38f), Rand(0.7f, 1.0f), Rand(0.45f, 0.6f), 1.0f);
	const ColorRGBA Glint = ColorRGBA(1.0f, 1.0f, 1.0f, Rand(0.8f, 1.0f));

	// the look and the details, the same for every emote
	const int Style = std::clamp((int)Rand(0.0f, 6.0f), 0, 5);
	const vec2 Look = vec2(Rand(-0.25f, 0.25f) * Rx, Rand(-0.2f, 0.2f) * Ry);
	const float IrisScale = Rand(0.5f, 0.75f);
	const float PupilScale = Rand(0.35f, 0.6f);
	const float SlitWidth = Rand(0.12f, 0.22f);
	const vec2 GlintOffset = vec2(Rand(-0.45f, 0.15f) * Rx, Rand(-0.5f, -0.2f) * Ry);
	const float GlintSize = Rand(0.12f, 0.22f) * Rx;
	const bool SecondGlint = Chance(0.4f);
	const bool Lashes = Chance(0.25f);
	const float LashLength = Rand(0.04f, 0.07f);
	const bool Brow = Chance(0.45f);
	const float BrowWidth = Rand(0.025f, 0.05f);
	const float BrowGap = Rand(0.2f, 0.45f) * Ry;
	const float BrowArch = Rand(0.0f, 0.04f);
	const float BrowTilt = Rand(-0.02f, 0.02f);
	const float LineWidth = Rand(0.04f, 0.06f);
	const bool Blush = Chance(0.3f);
	const ColorRGBA BlushColor = Hsl(Rand(0.93f, 1.02f), Rand(0.6f, 0.9f), Rand(0.6f, 0.75f), Rand(0.3f, 0.45f));

	const auto MakeEye = [&](std::vector<SShape> &vShapes, float Scale, float PupilFactor) {
		const vec2 R = Radius * Scale;
		const vec2 Middle = Center + Look * Scale;
		if(OutlineWidth > 0.0f && Style != 4)
			vShapes.push_back(Dot(Center, R + vec2(OutlineWidth, OutlineWidth), Dark));
		switch(Style)
		{
		case 0: // classic: the white, the iris, the pupil
			vShapes.push_back(Dot(Center, R, Sclera));
			vShapes.push_back(Dot(Middle, R * IrisScale, Iris));
			vShapes.push_back(Dot(Middle, R * (IrisScale * PupilScale * PupilFactor), Pupil));
			break;
		case 1: // one solid color
			vShapes.push_back(Dot(Center, R, Solid));
			break;
		case 2: // big iris with a lighter lower part
			vShapes.push_back(Dot(Center, R, Sclera));
			vShapes.push_back(Dot(Middle, R * 0.85f, Iris));
			vShapes.push_back(Dot(Middle + vec2(0.0f, R.y * 0.3f), vec2(R.x * 0.6f, R.y * 0.45f), IrisLight));
			vShapes.push_back(Dot(Middle, R * (0.85f * PupilScale * PupilFactor), Pupil));
			break;
		case 3: // cat: a colored eye with a slit
			vShapes.push_back(Dot(Center, R, CatColor));
			vShapes.push_back(Dot(Center + Look * (Scale * 0.5f), vec2(R.x * SlitWidth * PupilFactor, R.y * 0.85f), Pupil));
			break;
		case 4: // glowing
			vShapes.push_back(Dot(Center, R * 1.45f, Iris.WithAlpha(0.25f)));
			vShapes.push_back(Dot(Center, R, Iris));
			vShapes.push_back(Dot(Center, R * 0.55f, IrisLight));
			break;
		default: // a ring of iris around a light middle
			vShapes.push_back(Dot(Center, R, Sclera));
			vShapes.push_back(Dot(Middle, R * IrisScale, Iris));
			vShapes.push_back(Dot(Middle, R * (IrisScale * 0.62f), Sclera));
			vShapes.push_back(Dot(Middle, R * (IrisScale * 0.3f * PupilFactor), Pupil));
			break;
		}
		vShapes.push_back(Dot(Center + GlintOffset * Scale, vec2(GlintSize, GlintSize) * Scale, Glint));
		if(SecondGlint)
			vShapes.push_back(Dot(Center + vec2(-GlintOffset.x, -GlintOffset.y * 0.5f) * Scale, vec2(GlintSize, GlintSize) * (Scale * 0.45f), Glint));
		if(Lashes)
		{
			for(int i = 0; i < 3; ++i)
			{
				const float Angle = pi * (1.15f + i * 0.13f); // up and outwards (the outer side is the left)
				const vec2 Edge = Center + vec2(std::cos(Angle) * (R.x + OutlineWidth), std::sin(Angle) * (R.y + OutlineWidth));
				vShapes.push_back(Path({Edge, Edge + vec2(std::cos(Angle), std::sin(Angle)) * LashLength}, 0.02f, Dark, false));
			}
		}
	};
	// Tilt > 0 lowers the inner end (towards the middle of the face): angry; < 0: sad
	const auto MakeBrow = [&](std::vector<SShape> &vShapes, bool Force, float Raise, float Tilt) {
		if(!Brow && !Force)
			return;
		const float Y = std::max(Center.y - Ry - OutlineWidth - BrowGap - Raise, BrowWidth);
		const vec2 Outer = vec2(Center.x - Rx * 1.05f, Y - (BrowTilt + Tilt) * 0.5f);
		const vec2 Inner = vec2(std::min(Center.x + Rx * 1.05f, 0.6875f - BrowWidth), Y + (BrowTilt + Tilt) * 0.5f);
		vShapes.push_back(Curve(Outer, (Outer + Inner) * 0.5f - vec2(0.0f, BrowArch), Inner, BrowWidth, Dark));
	};

	for(auto &vShapes : Design.m_avShapes)
		vShapes.clear();
	Design.m_OverSkin = false;

	std::vector<SShape> &vNormal = Design.m_avShapes[SLOT_NORMAL];
	MakeEye(vNormal, 1.0f, 1.0f);
	MakeBrow(vNormal, false, 0.0f, 0.0f);

	std::vector<SShape> &vSurprise = Design.m_avShapes[SLOT_SURPRISE];
	MakeEye(vSurprise, 1.15f, 0.6f);
	MakeBrow(vSurprise, false, 0.05f, -0.01f);

	// angry: the top of the eye cut away along a slanted lid, the brow pulled down to the middle
	std::vector<SShape> &vAngry = Design.m_avShapes[SLOT_ANGRY];
	MakeEye(vAngry, 1.0f, 1.0f);
	{
		const vec2 LidOuter = vec2(Center.x - Rx * 1.4f, Center.y - Ry * 1.05f);
		const vec2 LidInner = vec2(Center.x + Rx * 1.4f, Center.y - Ry * 0.15f);
		const vec2 Up = normalize(vec2(LidInner.y - LidOuter.y, LidOuter.x - LidInner.x));
		const float Half = Ry * 1.2f;
		vAngry.push_back(Path({LidOuter + Up * Half, LidInner + Up * Half}, Half * 2.0f, Dark, true));
		vAngry.push_back(Path({LidOuter, LidInner}, LineWidth * 0.8f, Dark, false));
	}
	MakeBrow(vAngry, false, -0.02f, 0.07f);

	// happy: closed eyes curved up
	std::vector<SShape> &vHappy = Design.m_avShapes[SLOT_HAPPY];
	vHappy.push_back(Curve(vec2(Center.x - Rx, Center.y + Ry * 0.15f), vec2(Center.x, Center.y - Ry * 0.9f), vec2(Center.x + Rx, Center.y + Ry * 0.15f), LineWidth, Dark));
	if(Blush)
		vHappy.push_back(Dot(vec2(Center.x - Rx * 0.2f, Center.y + Ry * 0.85f), vec2(Rx * 0.75f, Ry * 0.3f), BlushColor));
	MakeBrow(vHappy, false, 0.03f, 0.0f);

	// pain: "> <", the point towards the middle of the face
	std::vector<SShape> &vPain = Design.m_avShapes[SLOT_PAIN];
	vPain.push_back(Path({vec2(Center.x - Rx * 0.7f, Center.y - Ry * 0.75f), vec2(Center.x + Rx * 0.6f, Center.y), vec2(Center.x - Rx * 0.7f, Center.y + Ry * 0.75f)}, LineWidth, Dark, false));
	MakeBrow(vPain, false, 0.02f, -0.06f);

	// blink (and frozen): a closed lid
	std::vector<SShape> &vBlink = Design.m_avShapes[SLOT_BLINK];
	vBlink.push_back(Curve(vec2(Center.x - Rx, Center.y), vec2(Center.x, Center.y + Ry * Rand(0.0f, 0.5f)), vec2(Center.x + Rx, Center.y), LineWidth, Dark));
	MakeBrow(vBlink, false, -0.01f, 0.0f);
}

// ---- sharing: FCEYES1:<code>:<base64(raw size + zlib(payload))> ----

static constexpr const char *SHARE_PREFIX = "FCEYES1:";
static constexpr float SHARE_SCALE = 1024.0f;

static int ShareQuantize(float Value)
{
	return std::clamp(round_to_int(Value * SHARE_SCALE), -100000, 100000);
}

static void SharePack(std::vector<unsigned char> &vOut, int Value)
{
	unsigned char aBuffer[CVariableInt::MAX_BYTES_PACKED];
	unsigned char *pEnd = CVariableInt::Pack(aBuffer, Value, sizeof(aBuffer));
	if(pEnd != nullptr)
		vOut.insert(vOut.end(), aBuffer, pEnd);
}

class CShareReader
{
	const unsigned char *m_pData;
	const unsigned char *m_pEnd;
	bool m_Error = false;

public:
	CShareReader(const unsigned char *pData, size_t Size) :
		m_pData(pData), m_pEnd(pData + Size) {}
	int Int()
	{
		if(m_Error || m_pData >= m_pEnd)
		{
			m_Error = true;
			return 0;
		}
		int Value = 0;
		const unsigned char *pNext = CVariableInt::Unpack(m_pData, &Value, (int)(m_pEnd - m_pData));
		if(pNext == nullptr)
		{
			m_Error = true;
			return 0;
		}
		m_pData = pNext;
		return Value;
	}
	bool Error() const { return m_Error; }
};

// fewer points for a freehand stroke (Ramer-Douglas-Peucker), the look stays the same
static std::vector<vec2> SimplifyPath(const std::vector<vec2> &vPoints, float Tolerance)
{
	if(vPoints.size() < 3)
		return vPoints;
	std::vector<bool> vKeep(vPoints.size(), false);
	vKeep.front() = vKeep.back() = true;
	std::vector<std::pair<size_t, size_t>> vSections = {{0, vPoints.size() - 1}};
	while(!vSections.empty())
	{
		const auto [First, Last] = vSections.back();
		vSections.pop_back();
		float Farthest = -1.0f;
		size_t FarthestIndex = First;
		for(size_t i = First + 1; i < Last; ++i)
		{
			const float Distance = SegmentDistance(vPoints[i], vPoints[First], vPoints[Last]);
			if(Distance > Farthest)
			{
				Farthest = Distance;
				FarthestIndex = i;
			}
		}
		if(Farthest > Tolerance)
		{
			vKeep[FarthestIndex] = true;
			vSections.emplace_back(First, FarthestIndex);
			vSections.emplace_back(FarthestIndex, Last);
		}
	}
	std::vector<vec2> vResult;
	for(size_t i = 0; i < vPoints.size(); ++i)
	{
		if(vKeep[i])
			vResult.push_back(vPoints[i]);
	}
	return vResult;
}

std::string CCustomEyes::ExportPreset(int Index) const
{
	if(Index < 0 || Index >= (int)m_vPresets.size())
		return "";
	const SPreset &Preset = m_vPresets[Index];

	std::vector<unsigned char> vPayload;
	SharePack(vPayload, 1); // version
	const int NameLength = std::min(str_length(Preset.m_Name.c_str()), 63);
	SharePack(vPayload, NameLength);
	for(int i = 0; i < NameLength; ++i)
		SharePack(vPayload, (unsigned char)Preset.m_Name[i]);
	SharePack(vPayload, Preset.m_Design.m_OverSkin ? 1 : 0);
	SharePack(vPayload, NUM_SLOTS);
	for(const auto &vShapes : Preset.m_Design.m_avShapes)
	{
		SharePack(vPayload, (int)vShapes.size());
		for(const SShape &Shape : vShapes)
		{
			SharePack(vPayload, Shape.m_Type | (Shape.m_Erase ? 4 : 0));
			for(const float Component : {Shape.m_Color.r, Shape.m_Color.g, Shape.m_Color.b, Shape.m_Color.a})
				SharePack(vPayload, std::clamp(round_to_int(Component * 255.0f), 0, 255));
			SharePack(vPayload, ShareQuantize(Shape.m_Size));
			if(Shape.m_Type == SHAPE_DOT)
			{
				const vec2 Center = Shape.m_vPoints.empty() ? vec2(0.5f, 0.5f) : Shape.m_vPoints[0];
				SharePack(vPayload, ShareQuantize(Center.x));
				SharePack(vPayload, ShareQuantize(Center.y));
				SharePack(vPayload, ShareQuantize(Shape.m_Radius.x));
				SharePack(vPayload, ShareQuantize(Shape.m_Radius.y));
			}
			else
			{
				const std::vector<vec2> vPoints = Shape.m_Type == SHAPE_STROKE ? SimplifyPath(Shape.m_vPoints, 0.0012f) : Shape.m_vPoints;
				SharePack(vPayload, (int)vPoints.size());
				int LastX = 0, LastY = 0;
				for(const vec2 &Point : vPoints)
				{
					const int X = ShareQuantize(Point.x);
					const int Y = ShareQuantize(Point.y);
					SharePack(vPayload, X - LastX);
					SharePack(vPayload, Y - LastY);
					LastX = X;
					LastY = Y;
				}
			}
		}
	}

	uLongf CompressedSize = compressBound((uLong)vPayload.size());
	std::vector<unsigned char> vBlob(4 + CompressedSize);
	const uint32_t RawSize = (uint32_t)vPayload.size();
	for(int i = 0; i < 4; ++i)
		vBlob[i] = (RawSize >> (8 * i)) & 0xff;
	if(compress2(vBlob.data() + 4, &CompressedSize, vPayload.data(), (uLong)vPayload.size(), Z_BEST_COMPRESSION) != Z_OK)
		return "";
	vBlob.resize(4 + CompressedSize);

	std::string Base64((vBlob.size() + 2) / 3 * 4 + 1, '\0');
	str_base64(Base64.data(), (int)Base64.size(), vBlob.data(), (int)vBlob.size());
	Base64.resize(str_length(Base64.c_str()));
	return std::string(SHARE_PREFIX) + Preset.m_aCode + ":" + Base64;
}

CCustomEyes::EImportResult CCustomEyes::ImportPreset(const char *pText, int *pIndex)
{
	*pIndex = -1;
	const char *pStart = str_find(pText, SHARE_PREFIX);
	if(pStart == nullptr)
		return IMPORT_INVALID;
	pStart += str_length(SHARE_PREFIX);
	// the code: 8 characters (older versions wrote 16, those get a new code)
	char aCode[32];
	int CodeLength = 0;
	while(CodeLength < 16 && IsPresetCodeChar(pStart[CodeLength]))
	{
		aCode[CodeLength] = pStart[CodeLength];
		++CodeLength;
	}
	aCode[CodeLength] = '\0';
	if(CodeLength == 0 || pStart[CodeLength] != ':')
		return IMPORT_INVALID;

	// the base64 part ends at the first character that can't be in it (the text may go on after it)
	std::string Base64;
	for(const char *p = pStart + CodeLength + 1; *p; ++p)
	{
		if(!IsPresetCodeChar(*p) && *p != '+' && *p != '/' && *p != '=')
			break;
		Base64 += *p;
	}
	if(Base64.size() < 8 || Base64.size() > 8 * 1024 * 1024)
		return IMPORT_INVALID;
	// a chat may cut the "=" padding at the end
	while(Base64.size() % 4 != 0)
		Base64 += '=';
	std::vector<unsigned char> vBlob(Base64.size() * 3 / 4 + 4);
	const int BlobSize = str_base64_decode(vBlob.data(), (int)vBlob.size(), Base64.c_str());
	if(BlobSize < 5)
		return IMPORT_INVALID;
	const uint32_t RawSize = vBlob[0] | (vBlob[1] << 8) | (vBlob[2] << 16) | ((uint32_t)vBlob[3] << 24);
	if(RawSize == 0 || RawSize > 16 * 1024 * 1024)
		return IMPORT_INVALID;
	std::vector<unsigned char> vPayload(RawSize);
	uLongf PayloadSize = RawSize;
	if(uncompress(vPayload.data(), &PayloadSize, vBlob.data() + 4, (uLong)(BlobSize - 4)) != Z_OK || PayloadSize != RawSize)
		return IMPORT_INVALID;

	CShareReader Reader(vPayload.data(), vPayload.size());
	if(Reader.Int() != 1)
		return IMPORT_INVALID;
	const int NameLength = Reader.Int();
	if(NameLength < 0 || NameLength > 63)
		return IMPORT_INVALID;
	std::string Name;
	for(int i = 0; i < NameLength; ++i)
		Name += (char)std::clamp(Reader.Int(), 1, 255);
	SDesign Design;
	Design.m_OverSkin = (Reader.Int() & 1) != 0;
	const int NumSlots = Reader.Int();
	if(NumSlots < 0 || NumSlots > 64)
		return IMPORT_INVALID;
	for(int Slot = 0; Slot < NumSlots && !Reader.Error(); ++Slot)
	{
		const int NumShapes = Reader.Int();
		if(NumShapes < 0 || NumShapes > 5000)
			return IMPORT_INVALID;
		for(int i = 0; i < NumShapes && !Reader.Error(); ++i)
		{
			SShape Shape;
			const int TypeFlags = Reader.Int();
			Shape.m_Type = TypeFlags & 3;
			Shape.m_Erase = (TypeFlags & 4) != 0;
			if(Shape.m_Type >= NUM_SHAPE_TYPES)
				return IMPORT_INVALID;
			Shape.m_Color.r = std::clamp(Reader.Int(), 0, 255) / 255.0f;
			Shape.m_Color.g = std::clamp(Reader.Int(), 0, 255) / 255.0f;
			Shape.m_Color.b = std::clamp(Reader.Int(), 0, 255) / 255.0f;
			Shape.m_Color.a = std::clamp(Reader.Int(), 0, 255) / 255.0f;
			Shape.m_Size = std::clamp(Reader.Int() / SHARE_SCALE, 0.002f, 2.0f);
			if(Shape.m_Type == SHAPE_DOT)
			{
				const float X = Reader.Int() / SHARE_SCALE;
				const float Y = Reader.Int() / SHARE_SCALE;
				Shape.m_vPoints = {vec2(std::clamp(X, -2.0f, 3.0f), std::clamp(Y, -2.0f, 3.0f))};
				Shape.m_Radius.x = std::clamp(Reader.Int() / SHARE_SCALE, 0.002f, 2.0f);
				Shape.m_Radius.y = std::clamp(Reader.Int() / SHARE_SCALE, 0.002f, 2.0f);
			}
			else
			{
				const int NumPoints = Reader.Int();
				if(NumPoints < 0 || NumPoints > 50000)
					return IMPORT_INVALID;
				int X = 0, Y = 0;
				for(int p = 0; p < NumPoints && !Reader.Error(); ++p)
				{
					X += Reader.Int();
					Y += Reader.Int();
					Shape.m_vPoints.emplace_back(std::clamp(X / SHARE_SCALE, -2.0f, 3.0f), std::clamp(Y / SHARE_SCALE, -2.0f, 3.0f));
				}
				if(Shape.m_vPoints.empty() || (Shape.m_Type == SHAPE_LINE && Shape.m_vPoints.size() != 2))
					continue;
			}
			if(Slot < NUM_SLOTS)
				Design.m_avShapes[Slot].push_back(std::move(Shape));
		}
	}
	if(Reader.Error())
		return IMPORT_INVALID;

	const int Existing = FindPreset(aCode);
	if(Existing >= 0)
	{
		*pIndex = Existing;
		return IMPORT_ALREADY_THERE;
	}
	if(Name.empty() || !str_utf8_check(Name.c_str()))
		Name = NumberedName("Импорт", "Imported");
	*pIndex = AddPresetWith(Design, Name, aCode);
	return IMPORT_ADDED;
}

void CCustomEyes::ApplyPreset(int Index)
{
	if(Index < 0 || Index >= (int)m_vPresets.size())
		return;
	SetDesign(m_vPresets[Index].m_Design);
	Save();
	m_AppliedPreset = Index;
}

void CCustomEyes::DeletePreset(int Index)
{
	if(Index < 0 || Index >= (int)m_vPresets.size())
		return;
	Graphics()->UnloadTexture(&m_vPresets[Index].m_PreviewTexture);
	m_vPresets.erase(m_vPresets.begin() + Index);
	if(m_AppliedPreset == Index)
		m_AppliedPreset = -1;
	else if(m_AppliedPreset > Index)
		--m_AppliedPreset;
	SavePresets();
}

const SCustomEyesRender *CCustomEyes::PresetRender(int Index)
{
	SPreset &Preset = m_vPresets[Index];
	if(!Preset.m_PreviewReady)
	{
		Preset.m_PreviewReady = true;
		Graphics()->UnloadTexture(&Preset.m_PreviewTexture);
		CImageInfo Image;
		if(!Preset.m_Design.m_avShapes[SLOT_NORMAL].empty() && Rasterize(Preset.m_Design.m_avShapes[SLOT_NORMAL], PREVIEW_TEXTURE_SIZE, Image))
			Preset.m_PreviewTexture = Graphics()->LoadTextureRawMove(Image, 0, "freedom_custom_eyes_preset");
	}
	for(auto &Texture : Preset.m_PreviewRender.m_aTextures)
		Texture = Preset.m_PreviewTexture;
	Preset.m_PreviewRender.m_OverSkin = Preset.m_Design.m_OverSkin;
	Preset.m_PreviewRender.m_Static = g_Config.m_FcCustomEyesStatic;
	return &Preset.m_PreviewRender;
}

// ---- files: freedom_eyes.json (your eyes), freedom_eyes_presets.json ----

static float JsonNumber(const json_value *pValue)
{
	if(pValue->type == json_integer)
		return (float)pValue->u.integer;
	if(pValue->type == json_double)
		return (float)pValue->u.dbl;
	return 0.0f;
}

static const json_value *JsonMember(const json_value *pObject, const char *pName)
{
	if(pObject == nullptr || pObject->type != json_object)
		return nullptr;
	for(unsigned i = 0; i < pObject->u.object.length; ++i)
	{
		if(str_comp(pObject->u.object.values[i].name, pName) == 0)
			return pObject->u.object.values[i].value;
	}
	return nullptr;
}

void CCustomEyes::ReadDesign(const json_value *pObject, SDesign &Design)
{
	for(auto &vShapes : Design.m_avShapes)
		vShapes.clear();
	Design.m_OverSkin = false;

	if(const json_value *pOverSkin = JsonMember(pObject, "over_skin"); pOverSkin && pOverSkin->type == json_boolean)
		Design.m_OverSkin = pOverSkin->u.boolean;

	const json_value *pSlots = JsonMember(pObject, "slots");
	if(!pSlots || pSlots->type != json_array)
		return;
	for(unsigned Slot = 0; Slot < pSlots->u.array.length && Slot < (unsigned)NUM_SLOTS; ++Slot)
	{
		const json_value *pShapes = pSlots->u.array.values[Slot];
		if(pShapes->type != json_array)
			continue;
		for(unsigned i = 0; i < pShapes->u.array.length; ++i)
		{
			const json_value *pShape = pShapes->u.array.values[i];
			const json_value *pType = JsonMember(pShape, "type");
			const json_value *pPoints = JsonMember(pShape, "points");
			if(!pType || !pPoints || pPoints->type != json_array || pPoints->u.array.length < 2)
				continue;
			SShape Shape;
			Shape.m_Type = std::clamp((int)JsonNumber(pType), 0, (int)NUM_SHAPE_TYPES - 1);
			if(const json_value *pErase = JsonMember(pShape, "erase"); pErase && pErase->type == json_boolean)
				Shape.m_Erase = pErase->u.boolean;
			if(const json_value *pColor = JsonMember(pShape, "color"); pColor && pColor->type == json_array && pColor->u.array.length == 4)
			{
				for(int c = 0; c < 4; ++c)
					Shape.m_Color[c] = std::clamp(JsonNumber(pColor->u.array.values[c]) / 255.0f, 0.0f, 1.0f);
			}
			if(const json_value *pSize = JsonMember(pShape, "size"))
				Shape.m_Size = std::clamp(JsonNumber(pSize) / COORD_SCALE, 0.002f, 2.0f);
			if(const json_value *pRadius = JsonMember(pShape, "radius"); pRadius && pRadius->type == json_array && pRadius->u.array.length == 2)
			{
				Shape.m_Radius.x = std::clamp(JsonNumber(pRadius->u.array.values[0]) / COORD_SCALE, 0.002f, 2.0f);
				Shape.m_Radius.y = std::clamp(JsonNumber(pRadius->u.array.values[1]) / COORD_SCALE, 0.002f, 2.0f);
			}
			for(unsigned p = 0; p + 1 < pPoints->u.array.length; p += 2)
				Shape.m_vPoints.emplace_back(JsonNumber(pPoints->u.array.values[p]) / COORD_SCALE, JsonNumber(pPoints->u.array.values[p + 1]) / COORD_SCALE);
			if(Shape.m_Type == SHAPE_LINE && Shape.m_vPoints.size() != 2)
				continue;
			if(Shape.m_Type == SHAPE_DOT)
				Shape.m_vPoints.resize(1);
			Design.m_avShapes[Slot].push_back(std::move(Shape));
		}
	}
}

void CCustomEyes::WriteDesign(CJsonWriter &Writer, const SDesign &Design)
{
	Writer.WriteAttribute("over_skin");
	Writer.WriteBoolValue(Design.m_OverSkin);
	Writer.WriteAttribute("slots");
	Writer.BeginArray();
	for(const auto &vShapes : Design.m_avShapes)
	{
		Writer.BeginArray();
		for(const SShape &Shape : vShapes)
		{
			Writer.BeginObject();
			Writer.WriteAttribute("type");
			Writer.WriteIntValue(Shape.m_Type);
			Writer.WriteAttribute("erase");
			Writer.WriteBoolValue(Shape.m_Erase);
			Writer.WriteAttribute("color");
			Writer.BeginArray();
			for(const float Component : {Shape.m_Color.r, Shape.m_Color.g, Shape.m_Color.b, Shape.m_Color.a})
				Writer.WriteIntValue(round_to_int(Component * 255.0f));
			Writer.EndArray();
			Writer.WriteAttribute("size");
			Writer.WriteIntValue(round_to_int(Shape.m_Size * COORD_SCALE));
			Writer.WriteAttribute("radius");
			Writer.BeginArray();
			Writer.WriteIntValue(round_to_int(Shape.m_Radius.x * COORD_SCALE));
			Writer.WriteIntValue(round_to_int(Shape.m_Radius.y * COORD_SCALE));
			Writer.EndArray();
			Writer.WriteAttribute("points");
			Writer.BeginArray();
			for(const vec2 &Point : Shape.m_vPoints)
			{
				Writer.WriteIntValue(round_to_int(Point.x * COORD_SCALE));
				Writer.WriteIntValue(round_to_int(Point.y * COORD_SCALE));
			}
			Writer.EndArray();
			Writer.EndObject();
		}
		Writer.EndArray();
	}
	Writer.EndArray();
}

static json_value *ReadJsonFile(IStorage *pStorage, const char *pFilename)
{
	void *pFileData;
	unsigned FileLength;
	if(!pStorage->ReadFile(pFilename, IStorage::TYPE_SAVE, &pFileData, &FileLength))
		return nullptr;
	json_value *pJson = JsonParse(static_cast<const json_char *>(pFileData), FileLength);
	free(pFileData);
	if(pJson == nullptr)
		log_error("custom_eyes", "failed to parse %s", pFilename);
	return pJson;
}

void CCustomEyes::Load()
{
	m_Design = SDesign();
	json_value *pJson = ReadJsonFile(Storage(), CUSTOM_EYES_FILE);
	if(pJson == nullptr)
		return;
	ReadDesign(pJson, m_Design);
	json_value_free(pJson);
}

void CCustomEyes::Save()
{
	IOHANDLE File = Storage()->OpenFile(CUSTOM_EYES_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
	{
		log_error("custom_eyes", "failed to open %s for writing", CUSTOM_EYES_FILE);
		return;
	}
	CJsonFileWriter Writer(File);
	Writer.BeginObject();
	Writer.WriteAttribute("version");
	Writer.WriteIntValue(1);
	WriteDesign(Writer, m_Design);
	Writer.EndObject();
	m_Unsaved = false;
}

void CCustomEyes::LoadPresets()
{
	m_vPresets.clear();
	json_value *pJson = ReadJsonFile(Storage(), CUSTOM_EYES_PRESETS_FILE);
	if(pJson == nullptr)
		return;
	const json_value *pPresets = JsonMember(pJson, "presets");
	if(pPresets && pPresets->type == json_array)
	{
		for(unsigned i = 0; i < pPresets->u.array.length; ++i)
		{
			const json_value *pPreset = pPresets->u.array.values[i];
			if(pPreset->type != json_object)
				continue;
			SPreset Preset;
			if(const json_value *pName = JsonMember(pPreset, "name"); pName && pName->type == json_string)
				Preset.m_Name = pName->u.string.ptr;
			if(const json_value *pCode = JsonMember(pPreset, "code"); pCode && pCode->type == json_string && IsValidPresetCode(pCode->u.string.ptr))
				str_copy(Preset.m_aCode, pCode->u.string.ptr);
			ReadDesign(pPreset, Preset.m_Design);
			m_vPresets.push_back(std::move(Preset));
		}
	}
	json_value_free(pJson);

	// presets from before the codes (or with a doubled one) get a new code
	bool NewCodes = false;
	for(size_t i = 0; i < m_vPresets.size(); ++i)
	{
		if(!IsValidPresetCode(m_vPresets[i].m_aCode) || FindPreset(m_vPresets[i].m_aCode) != (int)i)
		{
			// made in a buffer of its own: in the preset itself the check for a taken code would
			// find the preset itself and never end
			m_vPresets[i].m_aCode[0] = '\0';
			char aCode[PRESET_CODE_LENGTH + 1];
			MakeUniqueCode(aCode);
			str_copy(m_vPresets[i].m_aCode, aCode);
			NewCodes = true;
		}
	}
	if(NewCodes)
		SavePresets();
}

void CCustomEyes::SavePresets()
{
	IOHANDLE File = Storage()->OpenFile(CUSTOM_EYES_PRESETS_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
	{
		log_error("custom_eyes", "failed to open %s for writing", CUSTOM_EYES_PRESETS_FILE);
		return;
	}
	CJsonFileWriter Writer(File);
	Writer.BeginObject();
	Writer.WriteAttribute("version");
	Writer.WriteIntValue(1);
	Writer.WriteAttribute("presets");
	Writer.BeginArray();
	for(const SPreset &Preset : m_vPresets)
	{
		Writer.BeginObject();
		Writer.WriteAttribute("name");
		Writer.WriteStrValue(Preset.m_Name.c_str());
		Writer.WriteAttribute("code");
		Writer.WriteStrValue(Preset.m_aCode);
		WriteDesign(Writer, Preset.m_Design);
		Writer.EndObject();
	}
	Writer.EndArray();
	Writer.EndObject();
}
