/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "mapimages.h"

#include <base/dbg.h>
#include <base/log.h>
#include <base/math.h>
#include <base/mem.h>

#include <engine/gfx/image_manipulation.h>
#include <engine/graphics.h>
#include <engine/map.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <generated/client_data.h>

#include <game/client/gameclient.h>
#include <game/layers.h>
#include <game/localization.h>
#include <game/mapitems.h>

#include <algorithm>

CMapImages::CMapImages()
{
	m_Count = 0;
	std::fill(std::begin(m_aEntitiesIsLoaded), std::end(m_aEntitiesIsLoaded), false);
	std::fill(std::begin(m_aEntitiesFreezeRounding), std::end(m_aEntitiesFreezeRounding), -1);
	std::fill(std::begin(m_aEntitiesTeleRounding), std::end(m_aEntitiesTeleRounding), -1);
	m_SpeedupArrowIsLoaded = false;
	m_TuneColorsIsLoaded = false;

	str_copy(m_aEntitiesPath, "editor/entities_clear");

	static_assert(std::size(gs_apModEntitiesNames) == MAP_IMAGE_MOD_TYPE_COUNT, "Mod name string count is not equal to mod type count");
}

void CMapImages::OnInit()
{
	m_TextureScale = g_Config.m_ClTextEntitiesSize;
	InitOverlayTextures();

	if(str_comp(g_Config.m_ClAssetsEntities, "default") == 0)
		str_copy(m_aEntitiesPath, "editor/entities_clear");
	else
	{
		str_format(m_aEntitiesPath, sizeof(m_aEntitiesPath), "assets/entities/%s", g_Config.m_ClAssetsEntities);
	}

	Console()->Chain("cl_text_entities_size", ConchainClTextEntitiesSize, this);
}

void CMapImages::Unload()
{
	// unload all textures
	for(int i = 0; i < m_Count; i++)
	{
		Graphics()->UnloadTexture(&m_aTextures[i]);
	}
}

void CMapImages::OnMapLoadImpl(class CLayers *pLayers, IMap *pMap)
{
	Unload();

	int Start;
	pMap->GetType(MAPITEMTYPE_IMAGE, &Start, &m_Count);
	m_Count = std::clamp<int>(m_Count, 0, MAX_MAPIMAGES);

	unsigned char aTextureUsedByTileOrQuadLayerFlag[MAX_MAPIMAGES] = {0}; // 0: nothing, 1(as flag): tile layer, 2(as flag): quad layer
	for(int GroupIndex = 0; GroupIndex < pLayers->NumGroups(); GroupIndex++)
	{
		const CMapItemGroup *pGroup = pLayers->GetGroup(GroupIndex);
		if(!pGroup)
		{
			continue;
		}

		for(int LayerIndex = 0; LayerIndex < pGroup->m_NumLayers; LayerIndex++)
		{
			const CMapItemLayer *pLayer = pLayers->GetLayer(pGroup->m_StartLayer + LayerIndex);
			if(!pLayer)
			{
				continue;
			}

			if(pLayer->m_Type == LAYERTYPE_TILES)
			{
				const CMapItemLayerTilemap *pLayerTilemap = reinterpret_cast<const CMapItemLayerTilemap *>(pLayer);
				if(pLayerTilemap->m_Image >= 0 && pLayerTilemap->m_Image < m_Count)
				{
					aTextureUsedByTileOrQuadLayerFlag[pLayerTilemap->m_Image] |= 1;
				}
			}
			else if(pLayer->m_Type == LAYERTYPE_QUADS)
			{
				const CMapItemLayerQuads *pLayerQuads = reinterpret_cast<const CMapItemLayerQuads *>(pLayer);
				if(pLayerQuads->m_Image >= 0 && pLayerQuads->m_Image < m_Count)
				{
					aTextureUsedByTileOrQuadLayerFlag[pLayerQuads->m_Image] |= 2;
				}
			}
		}
	}

	// load new textures
	bool ShowWarning = false;
	for(int i = 0; i < m_Count; i++)
	{
		if(aTextureUsedByTileOrQuadLayerFlag[i] == 0)
		{
			// skip loading unused images
			continue;
		}

		const int LoadFlag = (((aTextureUsedByTileOrQuadLayerFlag[i] & 1) != 0) ? Graphics()->TextureLoadFlags() : 0) | (((aTextureUsedByTileOrQuadLayerFlag[i] & 2) != 0) ? 0 : (Graphics()->HasTextureArraysSupport() ? IGraphics::TEXLOAD_NO_2D_TEXTURE : 0));
		const CMapItemImage_v2 *pImg = static_cast<const CMapItemImage_v2 *>(pMap->GetItem(Start + i));

		const char *pName = pMap->GetDataString(pImg->m_ImageName);
		if(pName == nullptr || pName[0] == '\0')
		{
			if(pImg->m_External)
			{
				log_error("mapimages", "Failed to load map image %d: failed to load name.", i);
				ShowWarning = true;
				continue;
			}
			pName = "(error)";
		}

		if(pImg->m_Version > 1 && pImg->m_MustBe1 != 1)
		{
			log_error("mapimages", "Failed to load map image %d '%s': invalid map image type.", i, pName);
			ShowWarning = true;
			continue;
		}

		if(pImg->m_External)
		{
			char aPath[IO_MAX_PATH_LENGTH];
			bool Translated = false;
			if(Client()->IsSixup())
			{
				Translated =
					!str_comp(pName, "grass_doodads") ||
					!str_comp(pName, "grass_main") ||
					!str_comp(pName, "winter_main") ||
					!str_comp(pName, "generic_shadows") ||
					!str_comp(pName, "generic_unhookable") ||
					!str_comp(pName, "easter");
			}
			str_format(aPath, sizeof(aPath), "mapres/%s%s.png", pName, Translated ? "_0.7" : "");
			m_aTextures[i] = Graphics()->LoadTexture(aPath, IStorage::TYPE_ALL, LoadFlag);
		}
		else
		{
			if(pImg->m_Width <= 0 || pImg->m_Height <= 0)
			{
				log_error("mapimages", "Failed to load map image %d '%s': invalid image dimensions.", i, pName);
				ShowWarning = true;
				continue;
			}

			CImageInfo ImageInfo;
			ImageInfo.m_Width = pImg->m_Width;
			ImageInfo.m_Height = pImg->m_Height;
			ImageInfo.m_Format = CImageInfo::FORMAT_RGBA;
			ImageInfo.m_pData = static_cast<uint8_t *>(pMap->GetData(pImg->m_ImageData));
			if(ImageInfo.m_pData && (size_t)pMap->GetDataSize(pImg->m_ImageData) >= ImageInfo.DataSize())
			{
				char aTexName[IO_MAX_PATH_LENGTH];
				str_format(aTexName, sizeof(aTexName), "embedded: %s", pName);
				m_aTextures[i] = Graphics()->LoadTextureRaw(ImageInfo, LoadFlag, aTexName);
				pMap->UnloadData(pImg->m_ImageData);
			}
			else
			{
				pMap->UnloadData(pImg->m_ImageData);
				log_error("mapimages", "Failed to load map image %d: failed to load data.", i);
				ShowWarning = true;
				continue;
			}
		}
		pMap->UnloadData(pImg->m_ImageName);
		ShowWarning = ShowWarning || m_aTextures[i].IsNullTexture();
	}
	if(ShowWarning)
	{
		Client()->AddWarning(SWarning(Localize("Some map images could not be loaded. Check the local console for details.")));
	}
}

void CMapImages::OnMapLoad()
{
	OnMapLoadImpl(GameClient()->Layers(), GameClient()->Map());
}

void CMapImages::LoadBackground(class CLayers *pLayers, class IMap *pMap)
{
	OnMapLoadImpl(pLayers, pMap);
}

static EMapImageModType GetEntitiesModType(const CGameInfo &GameInfo)
{
	if(GameInfo.m_EntitiesFDDrace)
		return MAP_IMAGE_MOD_TYPE_FDDRACE;
	else if(GameInfo.m_EntitiesDDNet)
		return MAP_IMAGE_MOD_TYPE_DDNET;
	else if(GameInfo.m_EntitiesDDRace)
		return MAP_IMAGE_MOD_TYPE_DDRACE;
	else if(GameInfo.m_EntitiesRace)
		return MAP_IMAGE_MOD_TYPE_RACE;
	else if(GameInfo.m_EntitiesBW)
		return MAP_IMAGE_MOD_TYPE_BLOCKWORLDS;
	else if(GameInfo.m_EntitiesFNG)
		return MAP_IMAGE_MOD_TYPE_FNG;
	else if(GameInfo.m_EntitiesVanilla)
		return MAP_IMAGE_MOD_TYPE_VANILLA;
	else
		return MAP_IMAGE_MOD_TYPE_DDNET;
}

static bool IsValidTile(int LayerType, bool EntitiesAreMasked, EMapImageModType EntitiesModType, int TileIndex)
{
	if(TileIndex == TILE_AIR)
		return false;
	if(!EntitiesAreMasked)
		return true;

	if(EntitiesModType == MAP_IMAGE_MOD_TYPE_DDNET || EntitiesModType == MAP_IMAGE_MOD_TYPE_DDRACE)
	{
		if(EntitiesModType == MAP_IMAGE_MOD_TYPE_DDNET || TileIndex != TILE_SPEED_BOOST_OLD)
		{
			if(LayerType == MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH &&
				!IsValidGameTile(TileIndex) &&
				!IsValidFrontTile(TileIndex) &&
				!IsValidSpeedupTile(TileIndex) &&
				!IsValidTeleTile(TileIndex) &&
				!IsValidTuneTile(TileIndex))
			{
				return false;
			}
			else if(LayerType == MAP_IMAGE_ENTITY_LAYER_TYPE_SWITCH &&
				!IsValidSwitchTile(TileIndex))
			{
				return false;
			}
		}
	}
	else if(EntitiesModType == MAP_IMAGE_MOD_TYPE_RACE && IsCreditsTile(TileIndex))
	{
		return false;
	}
	else if(EntitiesModType == MAP_IMAGE_MOD_TYPE_FNG && IsCreditsTile(TileIndex))
	{
		return false;
	}
	else if(EntitiesModType == MAP_IMAGE_MOD_TYPE_VANILLA && IsCreditsTile(TileIndex))
	{
		return false;
	}
	return true;
}

static int FreezeTileType(int TileIndex)
{
	if(TileIndex == TILE_FREEZE)
		return 0;
	if(TileIndex == TILE_DFREEZE)
		return 1;
	if(TileIndex == TILE_LFREEZE)
		return 2;
	return -1;
}

// Freedom: the teleporters that round (fc_tele_rounding); the yellow "to" ones (TELEOUT and
// TELECHECKOUT, single destination tiles) stay square
static constexpr int gs_aRoundTeleTiles[] = {TILE_TELEINEVIL, TILE_TELEINWEAPON, TILE_TELEINHOOK, TILE_TELEIN, TILE_TELECHECK, TILE_TELECHECKIN, TILE_TELECHECKINEVIL};

static int TeleRoundTileType(int TileIndex)
{
	for(int Type = 0; Type < (int)std::size(gs_aRoundTeleTiles); ++Type)
	{
		if(gs_aRoundTeleTiles[Type] == TileIndex)
			return Type;
	}
	return -1;
}

static void ApplyFreezeRounding(CImageInfo &Image, size_t TileX, size_t TileY, size_t TileWidth, size_t TileHeight, int Rounding, unsigned char CornerMask)
{
	if(Rounding <= 0 || Image.m_Format != CImageInfo::FORMAT_RGBA)
		return;

	const float Radius = std::min(TileWidth, TileHeight) * (Rounding / 100.0f) * 0.25f;
	const float RadiusSquared = Radius * Radius;
	auto *pPixels = static_cast<uint8_t *>(Image.m_pData);
	for(size_t y = 0; y < TileHeight; ++y)
	{
		for(size_t x = 0; x < TileWidth; ++x)
		{
			const float PixelX = x + 0.5f;
			const float PixelY = y + 0.5f;
			float Dx = 0.0f;
			float Dy = 0.0f;
			if((CornerMask & 1) && PixelX < Radius && PixelY < Radius)
			{
				Dx = Radius - PixelX;
				Dy = Radius - PixelY;
			}
			else if((CornerMask & 2) && PixelX >= TileWidth - Radius && PixelY < Radius)
			{
				Dx = PixelX - (TileWidth - Radius);
				Dy = Radius - PixelY;
			}
			else if((CornerMask & 4) && PixelX < Radius && PixelY >= TileHeight - Radius)
			{
				Dx = Radius - PixelX;
				Dy = PixelY - (TileHeight - Radius);
			}
			else if((CornerMask & 8) && PixelX >= TileWidth - Radius && PixelY >= TileHeight - Radius)
			{
				Dx = PixelX - (TileWidth - Radius);
				Dy = PixelY - (TileHeight - Radius);
			}
			else
				continue;

			const float DistanceSquared = Dx * Dx + Dy * Dy;
			if(DistanceSquared <= RadiusSquared)
				continue;

			const size_t PixelOffset = ((TileY + y) * Image.m_Width + TileX + x) * 4 + 3;
			const float Coverage = std::clamp(Radius + 0.5f - std::sqrt(DistanceSquared), 0.0f, 1.0f);
			pPixels[PixelOffset] = static_cast<uint8_t>(pPixels[PixelOffset] * Coverage + 0.5f);
		}
	}
}

IGraphics::CTextureHandle CMapImages::GetEntities(EMapImageEntityLayerType EntityLayerType)
{
	const bool EntitiesAreMasked = !GameClient()->m_GameInfo.m_DontMaskEntities;
	const EMapImageModType EntitiesModType = GetEntitiesModType(GameClient()->m_GameInfo);
	const int EntitiesIndex = (EntitiesModType * 2) + (int)EntitiesAreMasked;
	const int FreezeRounding = g_Config.m_FcFreezeRounding;
	const int TeleRounding = g_Config.m_FcTeleRounding;

	if(m_aEntitiesIsLoaded[EntitiesIndex] && (m_aEntitiesFreezeRounding[EntitiesIndex] != FreezeRounding || m_aEntitiesTeleRounding[EntitiesIndex] != TeleRounding))
	{
		for(int LayerType = 0; LayerType < MAP_IMAGE_ENTITY_LAYER_TYPE_COUNT; ++LayerType)
			Graphics()->UnloadTexture(&m_aaEntitiesTextures[EntitiesIndex][LayerType]);
		Graphics()->UnloadTexture(&m_aTeleEntitiesTextures[EntitiesIndex]);
		m_aEntitiesIsLoaded[EntitiesIndex] = false;
		mem_zero(m_aaFreezeTileVariantIndices[EntitiesIndex], sizeof(m_aaFreezeTileVariantIndices[EntitiesIndex]));
		mem_zero(m_aaTeleTileVariantIndices[EntitiesIndex], sizeof(m_aaTeleTileVariantIndices[EntitiesIndex]));
	}

	if(!m_aEntitiesIsLoaded[EntitiesIndex])
	{
		m_aEntitiesIsLoaded[EntitiesIndex] = true;
		m_aEntitiesFreezeRounding[EntitiesIndex] = FreezeRounding;
		m_aEntitiesTeleRounding[EntitiesIndex] = TeleRounding;
		mem_zero(m_aaFreezeTileVariantIndices[EntitiesIndex], sizeof(m_aaFreezeTileVariantIndices[EntitiesIndex]));
		mem_zero(m_aaTeleTileVariantIndices[EntitiesIndex], sizeof(m_aaTeleTileVariantIndices[EntitiesIndex]));

		int TextureLoadFlag = 0;
		if(Graphics()->HasTextureArraysSupport())
			TextureLoadFlag = Graphics()->TextureLoadFlags() | IGraphics::TEXLOAD_NO_2D_TEXTURE;

		CImageInfo ImgInfo;
		char aPath[IO_MAX_PATH_LENGTH];
		str_format(aPath, sizeof(aPath), "%s/%s.png", m_aEntitiesPath, gs_apModEntitiesNames[EntitiesModType]);
		Graphics()->LoadPng(ImgInfo, aPath, IStorage::TYPE_ALL);

		// try as single ddnet replacement
		if(ImgInfo.m_pData == nullptr && EntitiesModType == MAP_IMAGE_MOD_TYPE_DDNET)
		{
			str_format(aPath, sizeof(aPath), "%s.png", m_aEntitiesPath);
			Graphics()->LoadPng(ImgInfo, aPath, IStorage::TYPE_ALL);
		}

		// try default
		if(ImgInfo.m_pData == nullptr)
		{
			str_format(aPath, sizeof(aPath), "editor/entities_clear/%s.png", gs_apModEntitiesNames[EntitiesModType]);
			Graphics()->LoadPng(ImgInfo, aPath, IStorage::TYPE_ALL);
		}

		if(ImgInfo.m_pData != nullptr)
		{
			if(FreezeRounding > 0 || TeleRounding > 0)
				ConvertToRgba(ImgInfo);

			CImageInfo BuildImageInfo;
			BuildImageInfo.m_Width = ImgInfo.m_Width;
			BuildImageInfo.m_Height = ImgInfo.m_Height;
			BuildImageInfo.m_Format = ImgInfo.m_Format;
			BuildImageInfo.Allocate(); // allocate already transparent image

			// convert tune tile to gray
			const size_t CopyWidth = ImgInfo.m_Width / 16;
			const size_t CopyHeight = ImgInfo.m_Height / 16;
			const size_t TuneTileX = static_cast<size_t>(TILE_TUNE % 16) * CopyWidth;
			const size_t TuneTileY = static_cast<size_t>(TILE_TUNE / 16) * CopyHeight;

			ConvertToGrayscaleRect(ImgInfo, TuneTileX, TuneTileY, CopyWidth, CopyHeight);

			struct SFreezeVariant
			{
				int m_SourceTile;
				int m_CornerMask;
				unsigned char m_VariantTile;
				int m_Rounding;
			};
			std::vector<SFreezeVariant> vFreezeVariants;
			if(FreezeRounding > 0 && EntitiesAreMasked)
			{
				std::vector<unsigned char> vFreeTiles;
				for(int TileIndex = 1; TileIndex < 256; ++TileIndex)
				{
					if(!IsValidTile(MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH, true, EntitiesModType, TileIndex))
						vFreeTiles.push_back(TileIndex);
				}

				constexpr int VariantsPerTile = 15;
				size_t FreeTileIndex = 0;
				if(FreezeRounding > 0)
				{
					constexpr int FreezeTileIndices[] = {TILE_FREEZE, TILE_DFREEZE, TILE_LFREEZE};
					if(vFreeTiles.size() - FreeTileIndex >= std::size(FreezeTileIndices) * VariantsPerTile)
					{
						for(size_t FreezeType = 0; FreezeType < std::size(FreezeTileIndices); ++FreezeType)
						{
							for(int CornerMask = 1; CornerMask < 16; ++CornerMask)
							{
								const unsigned char VariantTile = vFreeTiles[FreeTileIndex++];
								m_aaFreezeTileVariantIndices[EntitiesIndex][FreezeType][CornerMask] = VariantTile;
								vFreezeVariants.push_back({FreezeTileIndices[FreezeType], CornerMask, VariantTile, FreezeRounding});
							}
						}
					}
					else
					{
						log_error("mapimages", "Freeze rounding needs %d unused entity tiles, but only %zu are available.", (int)(std::size(FreezeTileIndices) * VariantsPerTile), vFreeTiles.size());
					}
				}
			}

			// build game layer
			for(int LayerType = 0; LayerType < MAP_IMAGE_ENTITY_LAYER_TYPE_COUNT; ++LayerType)
			{
				dbg_assert(!m_aaEntitiesTextures[EntitiesIndex][LayerType].IsValid(), "entities texture already loaded when it should not be");

				// set everything transparent
				mem_zero(BuildImageInfo.m_pData, BuildImageInfo.DataSize());

				for(int i = 0; i < 256; ++i)
				{
					int TileIndex = i;
					if(IsValidTile(LayerType, EntitiesAreMasked, EntitiesModType, TileIndex))
					{
						if(LayerType == MAP_IMAGE_ENTITY_LAYER_TYPE_SWITCH && TileIndex == TILE_SWITCHTIMEDOPEN)
						{
							TileIndex = 8;
						}

						const size_t OffsetX = (size_t)(TileIndex % 16) * CopyWidth;
						const size_t OffsetY = (size_t)(TileIndex / 16) * CopyHeight;
						BuildImageInfo.CopyRectFrom(ImgInfo, OffsetX, OffsetY, CopyWidth, CopyHeight, OffsetX, OffsetY);
					}
				}

				if(LayerType == MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH)
				{
					for(const SFreezeVariant &Variant : vFreezeVariants)
					{
						const size_t SourceX = (size_t)(Variant.m_SourceTile % 16) * CopyWidth;
						const size_t SourceY = (size_t)(Variant.m_SourceTile / 16) * CopyHeight;
						const size_t DestX = (size_t)(Variant.m_VariantTile % 16) * CopyWidth;
						const size_t DestY = (size_t)(Variant.m_VariantTile / 16) * CopyHeight;
						BuildImageInfo.CopyRectFrom(ImgInfo, SourceX, SourceY, CopyWidth, CopyHeight, DestX, DestY);
						ApplyFreezeRounding(BuildImageInfo, DestX, DestY, CopyWidth, CopyHeight, Variant.m_Rounding, Variant.m_CornerMask);
					}
				}

				m_aaEntitiesTextures[EntitiesIndex][LayerType] = Graphics()->LoadTextureRaw(BuildImageInfo, TextureLoadFlag, aPath);
			}

			// Freedom: the teleporter texture (fc_tele_rounding): the teleporter tiles at their usual slots,
			// their rounded variants in the other slots, cut exactly like the freeze ones
			if(TeleRounding > 0)
			{
				mem_zero(BuildImageInfo.m_pData, BuildImageInfo.DataSize());
				std::vector<unsigned char> vFreeTiles;
				for(int TileIndex = 1; TileIndex < 256; ++TileIndex)
				{
					const size_t OffsetX = (size_t)(TileIndex % 16) * CopyWidth;
					const size_t OffsetY = (size_t)(TileIndex / 16) * CopyHeight;
					if(IsValidTeleTile(TileIndex))
						BuildImageInfo.CopyRectFrom(ImgInfo, OffsetX, OffsetY, CopyWidth, CopyHeight, OffsetX, OffsetY);
					else
						vFreeTiles.push_back(TileIndex);
				}
				size_t FreeTileIndex = 0;
				for(int TeleType = 0; TeleType < (int)std::size(gs_aRoundTeleTiles) && FreeTileIndex + 15 <= vFreeTiles.size(); ++TeleType)
				{
					const int SourceTile = gs_aRoundTeleTiles[TeleType];
					const size_t SourceX = (size_t)(SourceTile % 16) * CopyWidth;
					const size_t SourceY = (size_t)(SourceTile / 16) * CopyHeight;
					for(int CornerMask = 1; CornerMask < 16; ++CornerMask)
					{
						const unsigned char VariantTile = vFreeTiles[FreeTileIndex++];
						m_aaTeleTileVariantIndices[EntitiesIndex][TeleType][CornerMask] = VariantTile;
						const size_t DestX = (size_t)(VariantTile % 16) * CopyWidth;
						const size_t DestY = (size_t)(VariantTile / 16) * CopyHeight;
						BuildImageInfo.CopyRectFrom(ImgInfo, SourceX, SourceY, CopyWidth, CopyHeight, DestX, DestY);
						ApplyFreezeRounding(BuildImageInfo, DestX, DestY, CopyWidth, CopyHeight, TeleRounding, CornerMask);
					}
				}
				m_aTeleEntitiesTextures[EntitiesIndex] = Graphics()->LoadTextureRaw(BuildImageInfo, TextureLoadFlag, aPath);
			}

			BuildImageInfo.Free();

			// build tune map from the tune tile
			if(Graphics()->HasTextureArraysSupport())
			{
				CImageInfo TuneMapInfo;
				TuneMapInfo.m_Width = ImgInfo.m_Width;
				TuneMapInfo.m_Height = ImgInfo.m_Height;
				TuneMapInfo.m_Format = ImgInfo.m_Format;
				TuneMapInfo.AllocateFillZero();

				for(int TileIndex = 1; TileIndex < 256; ++TileIndex)
				{
					size_t StartX = CopyWidth * (TileIndex % 16);
					size_t StartY = CopyHeight * (TileIndex / 16);
					TuneMapInfo.CopyRectFrom(ImgInfo, TuneTileX, TuneTileY, CopyWidth, CopyHeight, StartX, StartY);
					float Hue = std::fmod((TileIndex - 1) * normalized_golden_angle, 1.0f);
					ColorizeWithHueRect(TuneMapInfo, Hue, 0.75f, StartX, StartY, CopyWidth, CopyHeight);
				}
				m_TuneColorMapTexture = Graphics()->LoadTextureRawMove(TuneMapInfo, TextureLoadFlag);
				m_TuneColorsIsLoaded = true;
			}

			ImgInfo.Free();
		}
	}

	return m_aaEntitiesTextures[(EntitiesModType * 2) + (int)EntitiesAreMasked][EntityLayerType];
}

unsigned char CMapImages::GetFreezeTileVariant(unsigned char TileIndex, unsigned char CornerMask)
{
	const int FreezeType = FreezeTileType(TileIndex);
	if(FreezeType < 0 || CornerMask == 0 || g_Config.m_FcFreezeRounding <= 0)
		return TileIndex;

	const bool EntitiesAreMasked = !GameClient()->m_GameInfo.m_DontMaskEntities;
	if(!EntitiesAreMasked)
		return TileIndex;

	GetEntities(MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH);
	const EMapImageModType EntitiesModType = GetEntitiesModType(GameClient()->m_GameInfo);
	const int EntitiesIndex = (EntitiesModType * 2) + (int)EntitiesAreMasked;
	const unsigned char VariantTile = m_aaFreezeTileVariantIndices[EntitiesIndex][FreezeType][CornerMask & 15];
	return VariantTile == 0 ? TileIndex : VariantTile;
}

unsigned char CMapImages::GetTeleTileVariant(unsigned char TileIndex, unsigned char CornerMask)
{
	const int TeleType = TeleRoundTileType(TileIndex);
	if(TeleType < 0 || CornerMask == 0 || g_Config.m_FcTeleRounding <= 0)
		return TileIndex;

	GetEntities(MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH);
	const bool EntitiesAreMasked = !GameClient()->m_GameInfo.m_DontMaskEntities;
	const EMapImageModType EntitiesModType = GetEntitiesModType(GameClient()->m_GameInfo);
	const int EntitiesIndex = (EntitiesModType * 2) + (int)EntitiesAreMasked;
	if(!m_aTeleEntitiesTextures[EntitiesIndex].IsValid())
		return TileIndex;
	const unsigned char VariantTile = m_aaTeleTileVariantIndices[EntitiesIndex][TeleType][CornerMask & 15];
	return VariantTile == 0 ? TileIndex : VariantTile;
}

IGraphics::CTextureHandle CMapImages::GetTeleEntities()
{
	const IGraphics::CTextureHandle Entities = GetEntities(MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH);
	if(g_Config.m_FcTeleRounding <= 0)
		return Entities;
	const bool EntitiesAreMasked = !GameClient()->m_GameInfo.m_DontMaskEntities;
	const int EntitiesIndex = (GetEntitiesModType(GameClient()->m_GameInfo) * 2) + (int)EntitiesAreMasked;
	return m_aTeleEntitiesTextures[EntitiesIndex].IsValid() ? m_aTeleEntitiesTextures[EntitiesIndex] : Entities;
}

IGraphics::CTextureHandle CMapImages::GetSpeedupArrow()
{
	if(!m_SpeedupArrowIsLoaded)
	{
		int TextureLoadFlag = Graphics()->TextureLoadFlags() | IGraphics::TEXLOAD_NO_2D_TEXTURE;
		m_SpeedupArrowTexture = Graphics()->LoadTexture("editor/speed_arrow_array.png", IStorage::TYPE_ALL, TextureLoadFlag);
		m_SpeedupArrowIsLoaded = true;
	}
	return m_SpeedupArrowTexture;
}

IGraphics::CTextureHandle CMapImages::GetTuneColors()
{
	if(Graphics()->HasTextureArraysSupport())
	{
		if(!m_TuneColorsIsLoaded)
		{
			// load entities, this also loads the tune map
			GetEntities(EMapImageEntityLayerType::MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH);
			dbg_assert(m_TuneColorsIsLoaded, "Entities did not load the tune color map");
		}
		return m_TuneColorMapTexture;
	}
	else
	{
		return GetEntities(MAP_IMAGE_ENTITY_LAYER_TYPE_ALL_EXCEPT_SWITCH);
	}
}

IGraphics::CTextureHandle CMapImages::GetOverlayBottom()
{
	return m_OverlayBottomTexture;
}

IGraphics::CTextureHandle CMapImages::GetOverlayTop()
{
	return m_OverlayTopTexture;
}

IGraphics::CTextureHandle CMapImages::GetOverlayCenter()
{
	return m_OverlayCenterTexture;
}

void CMapImages::ChangeEntitiesPath(const char *pPath)
{
	if(str_comp(pPath, "default") == 0)
		str_copy(m_aEntitiesPath, "editor/entities_clear");
	else
	{
		str_format(m_aEntitiesPath, sizeof(m_aEntitiesPath), "assets/entities/%s", pPath);
	}

	for(int ModType = 0; ModType < MAP_IMAGE_MOD_TYPE_COUNT * 2; ++ModType)
	{
		if(m_aEntitiesIsLoaded[ModType])
		{
			for(int LayerType = 0; LayerType < MAP_IMAGE_ENTITY_LAYER_TYPE_COUNT; ++LayerType)
			{
				Graphics()->UnloadTexture(&m_aaEntitiesTextures[ModType][LayerType]);
			}
			Graphics()->UnloadTexture(&m_aTeleEntitiesTextures[ModType]);
			m_aEntitiesIsLoaded[ModType] = false;
			m_aEntitiesFreezeRounding[ModType] = -1;
			m_aEntitiesTeleRounding[ModType] = -1;
		}
	}
}

void CMapImages::ConchainClTextEntitiesSize(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	if(pResult->NumArguments())
	{
		CMapImages *pThis = static_cast<CMapImages *>(pUserData);
		pThis->SetTextureScale(g_Config.m_ClTextEntitiesSize);
	}
}

void CMapImages::SetTextureScale(int Scale)
{
	if(m_TextureScale == Scale)
		return;

	m_TextureScale = Scale;

	if(Graphics() && m_OverlayCenterTexture.IsValid()) // check if component was initialized
	{
		// reinitialize component
		Graphics()->UnloadTexture(&m_OverlayBottomTexture);
		Graphics()->UnloadTexture(&m_OverlayTopTexture);
		Graphics()->UnloadTexture(&m_OverlayCenterTexture);

		InitOverlayTextures();
	}
}

int CMapImages::GetTextureScale() const
{
	return m_TextureScale;
}

IGraphics::CTextureHandle CMapImages::UploadEntityLayerText(int TextureSize, int MaxWidth, int YOffset)
{
	CImageInfo TextImage;
	TextImage.m_Width = 1024;
	TextImage.m_Height = 1024;
	TextImage.m_Format = CImageInfo::FORMAT_RGBA;
	TextImage.AllocateFillZero();

	UpdateEntityLayerText(TextImage, TextureSize, MaxWidth, YOffset, 0);
	UpdateEntityLayerText(TextImage, TextureSize, MaxWidth, YOffset, 1);
	UpdateEntityLayerText(TextImage, TextureSize, MaxWidth, YOffset, 2, 255);

	const int TextureLoadFlag = Graphics()->TextureLoadFlags() | IGraphics::TEXLOAD_NO_2D_TEXTURE;
	return Graphics()->LoadTextureRawMove(TextImage, TextureLoadFlag);
}

void CMapImages::UpdateEntityLayerText(CImageInfo &TextImage, int TextureSize, int MaxWidth, int YOffset, int NumbersPower, int MaxNumber)
{
	char aBuf[4];
	int DigitsCount = NumbersPower + 1;

	int CurrentNumber = std::pow(10, NumbersPower);

	if(MaxNumber == -1)
		MaxNumber = CurrentNumber * 10 - 1;

	str_format(aBuf, sizeof(aBuf), "%d", CurrentNumber);

	int CurrentNumberSuitableFontSize = TextRender()->AdjustFontSize(aBuf, DigitsCount, TextureSize, MaxWidth);
	int UniversalSuitableFontSize = CurrentNumberSuitableFontSize * 0.92f; // should be smoothed enough to fit any digits combination

	YOffset += ((TextureSize - UniversalSuitableFontSize) / 2);

	for(; CurrentNumber <= MaxNumber; ++CurrentNumber)
	{
		str_format(aBuf, sizeof(aBuf), "%d", CurrentNumber);

		float x = (CurrentNumber % 16) * 64;
		float y = (CurrentNumber / 16) * 64;

		int ApproximateTextWidth = TextRender()->CalculateTextWidth(aBuf, DigitsCount, 0, UniversalSuitableFontSize);
		int XOffSet = (MaxWidth - std::clamp(ApproximateTextWidth, 0, MaxWidth)) / 2;

		TextRender()->UploadEntityLayerText(TextImage, (TextImage.m_Width / 16) - XOffSet, (TextImage.m_Height / 16) - YOffset, aBuf, DigitsCount, x + XOffSet, y + YOffset, UniversalSuitableFontSize);
	}
}

void CMapImages::InitOverlayTextures()
{
	int TextureSize = 64 * m_TextureScale / 100;
	TextureSize = std::clamp(TextureSize, 2, 64);
	int TextureToVerticalCenterOffset = (64 - TextureSize) / 2 + TextureSize * 0.1f; // should be used to move texture to the center of 64 pixels area

	if(!m_OverlayBottomTexture.IsValid())
	{
		m_OverlayBottomTexture = UploadEntityLayerText(TextureSize / 2, 64, 32 + TextureToVerticalCenterOffset / 2);
	}

	if(!m_OverlayTopTexture.IsValid())
	{
		m_OverlayTopTexture = UploadEntityLayerText(TextureSize / 2, 64, TextureToVerticalCenterOffset / 2);
	}

	if(!m_OverlayCenterTexture.IsValid())
	{
		m_OverlayCenterTexture = UploadEntityLayerText(TextureSize, 64, TextureToVerticalCenterOffset);
	}
}
