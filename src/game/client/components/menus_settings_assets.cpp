#include "menus.h"

#include <base/dbg.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/font_icons.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui_listbox.h>
#include <game/localization.h>

#include <algorithm>
#include <chrono>
#include <string>

using namespace std::chrono_literals;

// Freedom: Russian or English text, following the client language
static const char *AssetsText(const char *pRussian, const char *pEnglish)
{
	return str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? pRussian : pEnglish;
}

typedef std::function<void()> TMenuAssetScanLoadedFunc;

struct SMenuAssetScanUser
{
	void *m_pUser;
	TMenuAssetScanLoadedFunc m_LoadedFunc;
};

// IDs of the tabs in the Assets menu
enum
{
	ASSETS_TAB_ENTITIES = 0,
	ASSETS_TAB_GAME = 1,
	ASSETS_TAB_EMOTICONS = 2,
	ASSETS_TAB_PARTICLES = 3,
	ASSETS_TAB_HUD = 4,
	ASSETS_TAB_EXTRAS = 5,
	ASSETS_TAB_ARROW = 6, // Freedom: nameplate direction arrows (as in BestClient)
	ASSETS_TAB_AUDIO = 7, // Freedom: sound packs, folders in assets/audio (as in BestClient)
	ASSETS_TAB_CATALOG = 8, // Freedom: teedata.net catalog (not a local list)
	NUMBER_OF_ASSETS_TABS = 9,
};

void CMenus::LoadEntities(SCustomEntities *pEntitiesItem, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;

	char aPath[IO_MAX_PATH_LENGTH];
	if(str_comp(pEntitiesItem->m_aName, "default") == 0)
	{
		for(int i = 0; i < MAP_IMAGE_MOD_TYPE_COUNT; ++i)
		{
			str_format(aPath, sizeof(aPath), "editor/entities_clear/%s.png", gs_apModEntitiesNames[i]);
			pEntitiesItem->m_aImages[i].m_Texture = pThis->Graphics()->LoadTexture(aPath, IStorage::TYPE_ALL);
			if(!pEntitiesItem->m_RenderTexture.IsValid() || pEntitiesItem->m_RenderTexture.IsNullTexture())
				pEntitiesItem->m_RenderTexture = pEntitiesItem->m_aImages[i].m_Texture;
		}
	}
	else
	{
		for(int i = 0; i < MAP_IMAGE_MOD_TYPE_COUNT; ++i)
		{
			str_format(aPath, sizeof(aPath), "assets/entities/%s/%s.png", pEntitiesItem->m_aName, gs_apModEntitiesNames[i]);
			pEntitiesItem->m_aImages[i].m_Texture = pThis->Graphics()->LoadTexture(aPath, IStorage::TYPE_ALL);
			if(pEntitiesItem->m_aImages[i].m_Texture.IsNullTexture())
			{
				str_format(aPath, sizeof(aPath), "assets/entities/%s.png", pEntitiesItem->m_aName);
				pEntitiesItem->m_aImages[i].m_Texture = pThis->Graphics()->LoadTexture(aPath, IStorage::TYPE_ALL);
			}
			if(!pEntitiesItem->m_RenderTexture.IsValid() || pEntitiesItem->m_RenderTexture.IsNullTexture())
				pEntitiesItem->m_RenderTexture = pEntitiesItem->m_aImages[i].m_Texture;
		}
	}
}

int CMenus::EntitiesScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	if(IsDir)
	{
		if(pName[0] == '.')
			return 0;

		// default is reserved
		if(str_comp(pName, "default") == 0)
			return 0;

		SCustomEntities EntitiesItem;
		str_copy(EntitiesItem.m_aName, pName);
		CMenus::LoadEntities(&EntitiesItem, pUser);
		pThis->m_vEntitiesList.push_back(EntitiesItem);
	}
	else
	{
		if(str_endswith(pName, ".png"))
		{
			char aName[IO_MAX_PATH_LENGTH];
			str_truncate(aName, sizeof(aName), pName, str_length(pName) - 4);
			// default is reserved
			if(str_comp(aName, "default") == 0)
				return 0;

			SCustomEntities EntitiesItem;
			str_copy(EntitiesItem.m_aName, aName);
			CMenus::LoadEntities(&EntitiesItem, pUser);
			pThis->m_vEntitiesList.push_back(EntitiesItem);
		}
	}

	pRealUser->m_LoadedFunc();

	return 0;
}

template<typename TName>
static void LoadAsset(TName *pAssetItem, const char *pAssetName, IGraphics *pGraphics)
{
	char aPath[IO_MAX_PATH_LENGTH];
	if(str_comp(pAssetItem->m_aName, "default") == 0)
	{
		str_format(aPath, sizeof(aPath), "%s.png", pAssetName);
		pAssetItem->m_RenderTexture = pGraphics->LoadTexture(aPath, IStorage::TYPE_ALL);
	}
	else
	{
		str_format(aPath, sizeof(aPath), "assets/%s/%s.png", pAssetName, pAssetItem->m_aName);
		pAssetItem->m_RenderTexture = pGraphics->LoadTexture(aPath, IStorage::TYPE_ALL);
		if(pAssetItem->m_RenderTexture.IsNullTexture())
		{
			str_format(aPath, sizeof(aPath), "assets/%s/%s/%s.png", pAssetName, pAssetItem->m_aName, pAssetName);
			pAssetItem->m_RenderTexture = pGraphics->LoadTexture(aPath, IStorage::TYPE_ALL);
		}
	}
}

template<typename TName>
static int AssetScan(const char *pName, int IsDir, int DirType, std::vector<TName> &vAssetList, const char *pAssetName, IGraphics *pGraphics, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	if(IsDir)
	{
		if(pName[0] == '.')
			return 0;

		// default is reserved
		if(str_comp(pName, "default") == 0)
			return 0;

		TName AssetItem;
		str_copy(AssetItem.m_aName, pName);
		LoadAsset(&AssetItem, pAssetName, pGraphics);
		vAssetList.push_back(AssetItem);
	}
	else
	{
		if(str_endswith(pName, ".png"))
		{
			char aName[IO_MAX_PATH_LENGTH];
			str_truncate(aName, sizeof(aName), pName, str_length(pName) - 4);
			// default is reserved
			if(str_comp(aName, "default") == 0)
				return 0;

			TName AssetItem;
			str_copy(AssetItem.m_aName, aName);
			LoadAsset(&AssetItem, pAssetName, pGraphics);
			vAssetList.push_back(AssetItem);
		}
	}

	pRealUser->m_LoadedFunc();

	return 0;
}

int CMenus::GameScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	IGraphics *pGraphics = pThis->Graphics();
	return AssetScan(pName, IsDir, DirType, pThis->m_vGameList, "game", pGraphics, pUser);
}

int CMenus::EmoticonsScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	IGraphics *pGraphics = pThis->Graphics();
	return AssetScan(pName, IsDir, DirType, pThis->m_vEmoticonList, "emoticons", pGraphics, pUser);
}

int CMenus::ParticlesScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	IGraphics *pGraphics = pThis->Graphics();
	return AssetScan(pName, IsDir, DirType, pThis->m_vParticlesList, "particles", pGraphics, pUser);
}

int CMenus::HudScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	IGraphics *pGraphics = pThis->Graphics();
	return AssetScan(pName, IsDir, DirType, pThis->m_vHudList, "hud", pGraphics, pUser);
}

int CMenus::ExtrasScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	IGraphics *pGraphics = pThis->Graphics();
	return AssetScan(pName, IsDir, DirType, pThis->m_vExtrasList, "extras", pGraphics, pUser);
}

int CMenus::ArrowScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	IGraphics *pGraphics = pThis->Graphics();
	return AssetScan(pName, IsDir, DirType, pThis->m_vArrowList, "arrow", pGraphics, pUser);
}

// a sound pack is a folder, there is nothing to preview
int CMenus::AudioScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	auto *pRealUser = (SMenuAssetScanUser *)pUser;
	auto *pThis = (CMenus *)pRealUser->m_pUser;
	if(!IsDir || pName[0] == '.' || str_comp(pName, "default") == 0)
		return 0;
	for(const SCustomAudio &Audio : pThis->m_vAudioList)
	{
		if(str_comp(Audio.m_aName, pName) == 0)
			return 0;
	}
	SCustomAudio AudioItem;
	str_copy(AudioItem.m_aName, pName);
	pThis->m_vAudioList.push_back(AudioItem);
	pRealUser->m_LoadedFunc();
	return 0;
}

static std::vector<const CMenus::SCustomEntities *> gs_vpSearchEntitiesList;
static std::vector<const CMenus::SCustomGame *> gs_vpSearchGamesList;
static std::vector<const CMenus::SCustomEmoticon *> gs_vpSearchEmoticonsList;
static std::vector<const CMenus::SCustomParticle *> gs_vpSearchParticlesList;
static std::vector<const CMenus::SCustomHud *> gs_vpSearchHudList;
static std::vector<const CMenus::SCustomExtras *> gs_vpSearchExtrasList;
static std::vector<const CMenus::SCustomArrow *> gs_vpSearchArrowList;
static std::vector<const CMenus::SCustomAudio *> gs_vpSearchAudioList;

static bool gs_aInitCustomList[NUMBER_OF_ASSETS_TABS] = {
	true,
};

static size_t gs_aCustomListSize[NUMBER_OF_ASSETS_TABS] = {
	0,
};

static CLineInputBuffered<64> s_aFilterInputs[NUMBER_OF_ASSETS_TABS];

static int s_CurCustomTab = ASSETS_TAB_ENTITIES;

// Freedom: asset folder of a local assets tab (also the key prefix of the asset metadata)
static const char *AssetTabFolder(int Tab)
{
	switch(Tab)
	{
	case ASSETS_TAB_ENTITIES: return "entities";
	case ASSETS_TAB_GAME: return "game";
	case ASSETS_TAB_EMOTICONS: return "emoticons";
	case ASSETS_TAB_PARTICLES: return "particles";
	case ASSETS_TAB_HUD: return "hud";
	case ASSETS_TAB_EXTRAS: return "extras";
	case ASSETS_TAB_ARROW: return "arrow";
	case ASSETS_TAB_AUDIO: return "audio";
	}
	return "";
}

static bool IsLocalAssetFolder(const char *pFolder)
{
	for(int Tab = ASSETS_TAB_ENTITIES; Tab <= ASSETS_TAB_AUDIO; ++Tab)
	{
		if(str_comp(pFolder, AssetTabFolder(Tab)) == 0)
			return true;
	}
	return false;
}

static std::string AssetMetaKey(const char *pFolder, const char *pName)
{
	std::string Key = pFolder;
	Key += '/';
	Key += pName;
	return Key;
}

// the lists are rebuilt (order and quick search) after a favorite or a name changed
static void InvalidateAssetLists()
{
	for(bool &Init : gs_aInitCustomList)
		Init = true;
}

bool CMenus::IsAssetFavorite(const char *pFolder, const char *pName) const
{
	const auto It = m_AssetMeta.find(AssetMetaKey(pFolder, pName));
	return It != m_AssetMeta.end() && It->second.m_Favorite;
}

const char *CMenus::AssetDisplayName(const char *pFolder, const char *pName) const
{
	const auto It = m_AssetMeta.find(AssetMetaKey(pFolder, pName));
	if(It == m_AssetMeta.end() || It->second.m_DisplayName.empty())
		return pName;
	return It->second.m_DisplayName.c_str();
}

void CMenus::SetAssetFavorite(const char *pFolder, const char *pName, bool Favorite)
{
	if(!IsLocalAssetFolder(pFolder) || pName[0] == '\0')
		return;
	const std::string Key = AssetMetaKey(pFolder, pName);
	if(Favorite)
	{
		m_AssetMeta[Key].m_Favorite = true;
	}
	else
	{
		const auto It = m_AssetMeta.find(Key);
		if(It == m_AssetMeta.end())
			return;
		It->second.m_Favorite = false;
		if(It->second.m_DisplayName.empty())
			m_AssetMeta.erase(It);
	}
	InvalidateAssetLists();
}

void CMenus::SetAssetDisplayName(const char *pFolder, const char *pName, const char *pDisplayName)
{
	if(!IsLocalAssetFolder(pFolder) || pName[0] == '\0')
		return;
	// spaces around the name are dropped; an empty name (or the file name itself) resets it
	char aDisplayName[64];
	str_copy(aDisplayName, str_utf8_skip_whitespaces(pDisplayName));
	str_utf8_trim_right(aDisplayName);
	const std::string Key = AssetMetaKey(pFolder, pName);
	if(aDisplayName[0] == '\0' || str_comp(aDisplayName, pName) == 0)
	{
		const auto It = m_AssetMeta.find(Key);
		if(It == m_AssetMeta.end())
			return;
		It->second.m_DisplayName.clear();
		if(!It->second.m_Favorite)
			m_AssetMeta.erase(It);
	}
	else
	{
		m_AssetMeta[Key].m_DisplayName = aDisplayName;
	}
	InvalidateAssetLists();
}

void CMenus::StartAssetRename(const char *pFolder, const char *pName)
{
	FinishAssetRename(true); // another name that was still being edited
	str_copy(m_aAssetRenameFolder, pFolder);
	str_copy(m_aAssetRenameName, pName);
	// the whole name is selected: typing replaces it, the arrows/End keep it
	m_AssetRenameInput.Set(AssetDisplayName(pFolder, pName));
	m_AssetRenameInput.SelectAll();
	m_AssetRenameStarting = true;
	m_AssetRenameActivated = false;
	Ui()->SetActiveItem(&m_AssetRenameInput);
}

void CMenus::FinishAssetRename(bool Save)
{
	if(m_aAssetRenameName[0] == '\0')
		return;
	if(Save)
		SetAssetDisplayName(m_aAssetRenameFolder, m_aAssetRenameName, m_AssetRenameInput.GetString());
	m_aAssetRenameFolder[0] = '\0';
	m_aAssetRenameName[0] = '\0';
	m_AssetRenameStarting = false;
	m_AssetRenameActivated = false;
	m_AssetRenameInput.Deactivate();
}

bool CMenus::AssetInCurrentTab(const char *pFolder, const char *pName) const
{
	const auto It = m_AssetTabs.find(pFolder);
	if(It == m_AssetTabs.end() || It->second.m_Current == ASSET_TAB_ALL)
		return true;
	if(It->second.m_Current == ASSET_TAB_FAVORITES)
		return IsAssetFavorite(pFolder, pName);
	const size_t Own = It->second.m_Current - NUM_FIXED_ASSET_TABS;
	return Own < It->second.m_vpOwn.size() && It->second.m_vpOwn[Own]->m_Assets.contains(pName);
}

CMenus::SAssetTab *CMenus::FindAssetTab(const char *pFolder, const char *pTab)
{
	const auto It = m_AssetTabs.find(pFolder);
	if(It == m_AssetTabs.end())
		return nullptr;
	for(const auto &pOwn : It->second.m_vpOwn)
	{
		if(pOwn->m_Name == pTab)
			return pOwn.get();
	}
	return nullptr;
}

// Freedom: the tab with this name, a new one if there is none (nullptr: not possible)
CMenus::SAssetTab *CMenus::AddAssetTab(const char *pFolder, const char *pTab)
{
	// the same length as the text field for the name
	char aName[64];
	str_copy(aName, str_utf8_skip_whitespaces(pTab));
	str_utf8_trim_right(aName);
	if(!IsLocalAssetFolder(pFolder) || aName[0] == '\0')
		return nullptr;
	if(SAssetTab *pOld = FindAssetTab(pFolder, aName))
		return pOld;
	auto &vpOwn = m_AssetTabs[pFolder].m_vpOwn;
	if(vpOwn.size() >= MAX_OWN_ASSET_TABS)
		return nullptr;
	vpOwn.push_back(std::make_unique<SAssetTab>());
	vpOwn.back()->m_Name = aName;
	return vpOwn.back().get();
}

// Freedom: a tab that gets its name from the user right away
CMenus::SAssetTab *CMenus::AddNewAssetTab(const char *pFolder)
{
	FinishAssetTabRename(true);
	char aName[64];
	str_copy(aName, AssetsText("Новая вкладка", "New tab"));
	for(int i = 2; FindAssetTab(pFolder, aName) != nullptr; ++i)
		str_format(aName, sizeof(aName), "%s %d", AssetsText("Новая вкладка", "New tab"), i);
	SAssetTab *pTab = AddAssetTab(pFolder, aName);
	if(pTab)
		StartAssetTabRename(pFolder, pTab);
	return pTab;
}

void CMenus::DeleteAssetTab(const char *pFolder, const SAssetTab *pTab)
{
	if(m_pAssetTabRename == pTab)
		FinishAssetTabRename(false);
	SAssetTabs &Tabs = m_AssetTabs[pFolder];
	for(size_t i = 0; i < Tabs.m_vpOwn.size(); ++i)
	{
		if(Tabs.m_vpOwn[i].get() != pTab)
			continue;
		const int Index = NUM_FIXED_ASSET_TABS + (int)i;
		if(Tabs.m_Current == Index)
			Tabs.m_Current = ASSET_TAB_ALL;
		else if(Tabs.m_Current > Index)
			--Tabs.m_Current;
		Tabs.m_vpOwn.erase(Tabs.m_vpOwn.begin() + i);
		break;
	}
	InvalidateAssetLists();
}

void CMenus::StartAssetTabRename(const char *pFolder, SAssetTab *pTab)
{
	FinishAssetRename(true);
	FinishAssetTabRename(true);
	str_copy(m_aAssetTabRenameFolder, pFolder);
	m_pAssetTabRename = pTab;
	m_AssetTabRenameInput.Set(pTab->m_Name.c_str());
	m_AssetTabRenameInput.SelectAll();
	m_AssetTabRenameStarting = true;
	m_AssetTabRenameActivated = false;
	Ui()->SetActiveItem(&m_AssetTabRenameInput);
}

void CMenus::FinishAssetTabRename(bool Save)
{
	if(!m_pAssetTabRename)
		return;
	if(Save)
	{
		char aName[64];
		str_copy(aName, str_utf8_skip_whitespaces(m_AssetTabRenameInput.GetString()));
		str_utf8_trim_right(aName);
		// two tabs of a category never have the same name, an empty one keeps the old name
		if(aName[0] != '\0' && FindAssetTab(m_aAssetTabRenameFolder, aName) == nullptr)
			m_pAssetTabRename->m_Name = aName;
	}
	m_pAssetTabRename = nullptr;
	m_aAssetTabRenameFolder[0] = '\0';
	m_AssetTabRenameStarting = false;
	m_AssetTabRenameActivated = false;
	m_AssetTabRenameInput.Deactivate();
}

void CMenus::ConAssetTab(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CMenus *>(pUserData)->AddAssetTab(pResult->GetString(0), pResult->GetString(1));
}

void CMenus::ConAssetTabAdd(IConsole::IResult *pResult, void *pUserData)
{
	SAssetTab *pTab = static_cast<CMenus *>(pUserData)->AddAssetTab(pResult->GetString(0), pResult->GetString(1));
	if(pTab && pResult->GetString(2)[0] != '\0')
	{
		pTab->m_Assets.insert(pResult->GetString(2));
		InvalidateAssetLists();
	}
}

void CMenus::ConAssetFavorite(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CMenus *>(pUserData)->SetAssetFavorite(pResult->GetString(0), pResult->GetString(1), true);
}

void CMenus::ConAssetName(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CMenus *>(pUserData)->SetAssetDisplayName(pResult->GetString(0), pResult->GetString(1), pResult->GetString(2));
}

void CMenus::AssetMetaSaveCallback(IConfigManager *pConfigManager, void *pUserData)
{
	const CMenus *pSelf = static_cast<const CMenus *>(pUserData);
	for(const auto &[Key, Meta] : pSelf->m_AssetMeta)
	{
		const size_t Slash = Key.find('/');
		if(Slash == std::string::npos)
			continue;
		// names are written quoted and escaped, so spaces and quotes survive the config file
		char aFolder[64];
		char aName[128];
		char *pDst = aFolder;
		str_escape(&pDst, Key.substr(0, Slash).c_str(), aFolder + sizeof(aFolder));
		pDst = aName;
		str_escape(&pDst, Key.c_str() + Slash + 1, aName + sizeof(aName));

		char aLine[512];
		if(Meta.m_Favorite)
		{
			str_format(aLine, sizeof(aLine), "fc_asset_favorite \"%s\" \"%s\"", aFolder, aName);
			pConfigManager->WriteLine(aLine, ConfigDomain::FREEDOMASSETS);
		}
		if(!Meta.m_DisplayName.empty())
		{
			char aDisplayName[192];
			pDst = aDisplayName;
			str_escape(&pDst, Meta.m_DisplayName.c_str(), aDisplayName + sizeof(aDisplayName));
			str_format(aLine, sizeof(aLine), "fc_asset_name \"%s\" \"%s\" \"%s\"", aFolder, aName, aDisplayName);
			pConfigManager->WriteLine(aLine, ConfigDomain::FREEDOMASSETS);
		}
	}
	for(const auto &[Folder, Tabs] : pSelf->m_AssetTabs)
	{
		for(const auto &pOwn : Tabs.m_vpOwn)
		{
			char aTab[192];
			char *pDst = aTab;
			str_escape(&pDst, pOwn->m_Name.c_str(), aTab + sizeof(aTab));
			char aLine[512];
			str_format(aLine, sizeof(aLine), "fc_asset_tab \"%s\" \"%s\"", Folder.c_str(), aTab);
			pConfigManager->WriteLine(aLine, ConfigDomain::FREEDOMASSETS);
			for(const std::string &Asset : pOwn->m_Assets)
			{
				char aName[128];
				pDst = aName;
				str_escape(&pDst, Asset.c_str(), aName + sizeof(aName));
				str_format(aLine, sizeof(aLine), "fc_asset_tab_add \"%s\" \"%s\" \"%s\"", Folder.c_str(), aTab, aName);
				pConfigManager->WriteLine(aLine, ConfigDomain::FREEDOMASSETS);
			}
		}
	}
}

// Freedom: the open tab of the category, and the quick search (matches the shown name as well as the file name)
template<typename TName>
static bool AssetMatchesFilter(const TName *pAsset, const CMenus *pMenus, const char *pFolder)
{
	if(!pMenus->AssetInCurrentTab(pFolder, pAsset->m_aName))
		return false;
	CLineInputBuffered<64> &Filter = s_aFilterInputs[s_CurCustomTab];
	if(Filter.IsEmpty())
		return true;
	return str_utf8_find_nocase(pAsset->m_aName, Filter.GetString()) != nullptr ||
	       str_utf8_find_nocase(pMenus->AssetDisplayName(pFolder, pAsset->m_aName), Filter.GetString()) != nullptr;
}

// Freedom: favorites first, then by the shown name (the file name unless the asset was renamed,
// so without favorites and names the order is the same as before)
template<typename TName>
static void SortAssetSearchList(std::vector<const TName *> &vpSearchList, const CMenus *pMenus, const char *pFolder)
{
	std::stable_sort(vpSearchList.begin(), vpSearchList.end(), [&](const TName *pA, const TName *pB) {
		const bool FavoriteA = pMenus->IsAssetFavorite(pFolder, pA->m_aName);
		const bool FavoriteB = pMenus->IsAssetFavorite(pFolder, pB->m_aName);
		if(FavoriteA != FavoriteB)
			return FavoriteA;
		return str_comp(pMenus->AssetDisplayName(pFolder, pA->m_aName), pMenus->AssetDisplayName(pFolder, pB->m_aName)) < 0;
	});
}

static const CMenus::SCustomItem *GetCustomItem(int CurTab, size_t Index)
{
	if(CurTab == ASSETS_TAB_ENTITIES)
		return gs_vpSearchEntitiesList[Index];
	else if(CurTab == ASSETS_TAB_GAME)
		return gs_vpSearchGamesList[Index];
	else if(CurTab == ASSETS_TAB_EMOTICONS)
		return gs_vpSearchEmoticonsList[Index];
	else if(CurTab == ASSETS_TAB_PARTICLES)
		return gs_vpSearchParticlesList[Index];
	else if(CurTab == ASSETS_TAB_HUD)
		return gs_vpSearchHudList[Index];
	else if(CurTab == ASSETS_TAB_EXTRAS)
		return gs_vpSearchExtrasList[Index];
	else if(CurTab == ASSETS_TAB_ARROW)
		return gs_vpSearchArrowList[Index];
	else if(CurTab == ASSETS_TAB_AUDIO)
		return gs_vpSearchAudioList[Index];
	dbg_assert_failed("Invalid CurTab: %d", CurTab);
}

template<typename TName>
static void ClearAssetList(std::vector<TName> &vList, IGraphics *pGraphics)
{
	for(TName &Asset : vList)
	{
		pGraphics->UnloadTexture(&Asset.m_RenderTexture);
	}
	vList.clear();
}

void CMenus::ClearCustomItems(int CurTab)
{
	if(CurTab == ASSETS_TAB_ENTITIES)
	{
		for(auto &Entity : m_vEntitiesList)
		{
			for(auto &Image : Entity.m_aImages)
			{
				Graphics()->UnloadTexture(&Image.m_Texture);
			}
		}
		m_vEntitiesList.clear();

		// reload current entities
		GameClient()->m_MapImages.ChangeEntitiesPath(g_Config.m_ClAssetsEntities);
	}
	else if(CurTab == ASSETS_TAB_GAME)
	{
		ClearAssetList(m_vGameList, Graphics());

		// reload current game skin
		GameClient()->LoadGameSkin(g_Config.m_ClAssetGame);
	}
	else if(CurTab == ASSETS_TAB_EMOTICONS)
	{
		ClearAssetList(m_vEmoticonList, Graphics());

		// reload current emoticons skin
		GameClient()->LoadEmoticonsSkin(g_Config.m_ClAssetEmoticons);
	}
	else if(CurTab == ASSETS_TAB_PARTICLES)
	{
		ClearAssetList(m_vParticlesList, Graphics());

		// reload current particles skin
		GameClient()->LoadParticlesSkin(g_Config.m_ClAssetParticles);
	}
	else if(CurTab == ASSETS_TAB_HUD)
	{
		ClearAssetList(m_vHudList, Graphics());

		// reload current hud skin
		GameClient()->LoadHudSkin(g_Config.m_ClAssetHud);
	}
	else if(CurTab == ASSETS_TAB_EXTRAS)
	{
		ClearAssetList(m_vExtrasList, Graphics());

		// reload current DDNet particles skin
		GameClient()->LoadExtrasSkin(g_Config.m_ClAssetExtras);
	}
	else if(CurTab == ASSETS_TAB_ARROW)
	{
		ClearAssetList(m_vArrowList, Graphics());
		GameClient()->LoadArrowAsset(g_Config.m_ClAssetArrow);
	}
	else if(CurTab == ASSETS_TAB_AUDIO)
	{
		m_vAudioList.clear();
		// files of the current pack may have changed
		GameClient()->m_Sounds.ReloadSamples();
	}
	else
	{
		dbg_assert_failed("Invalid CurTab: %d", CurTab);
	}
	gs_aInitCustomList[CurTab] = true;
}

void CMenus::ReloadLocalAssetTab(const char *pAssetFolder)
{
	if(str_comp(pAssetFolder, "entities") == 0)
		ClearCustomItems(ASSETS_TAB_ENTITIES);
	else if(str_comp(pAssetFolder, "game") == 0)
		ClearCustomItems(ASSETS_TAB_GAME);
	else if(str_comp(pAssetFolder, "emoticons") == 0)
		ClearCustomItems(ASSETS_TAB_EMOTICONS);
	else if(str_comp(pAssetFolder, "particles") == 0)
		ClearCustomItems(ASSETS_TAB_PARTICLES);
	else if(str_comp(pAssetFolder, "hud") == 0)
		ClearCustomItems(ASSETS_TAB_HUD);
	else if(str_comp(pAssetFolder, "extras") == 0)
		ClearCustomItems(ASSETS_TAB_EXTRAS);
	else if(str_comp(pAssetFolder, "arrow") == 0)
		ClearCustomItems(ASSETS_TAB_ARROW);
	else if(str_comp(pAssetFolder, "audio") == 0)
		ClearCustomItems(ASSETS_TAB_AUDIO);
}

template<typename TName, typename TCaller>
static void InitAssetList(std::vector<TName> &vAssetList, const char *pAssetPath, const char *pAssetName, FS_LISTDIR_CALLBACK pfnCallback, IGraphics *pGraphics, IStorage *pStorage, TCaller Caller)
{
	if(vAssetList.empty())
	{
		TName AssetItem;
		str_copy(AssetItem.m_aName, "default");
		LoadAsset(&AssetItem, pAssetName, pGraphics);
		vAssetList.push_back(AssetItem);

		// load assets
		pStorage->ListDirectory(IStorage::TYPE_ALL, pAssetPath, pfnCallback, Caller);
		std::sort(vAssetList.begin(), vAssetList.end());
	}
	if(vAssetList.size() != gs_aCustomListSize[s_CurCustomTab])
		gs_aInitCustomList[s_CurCustomTab] = true;
}

template<typename TName>
static int InitSearchList(std::vector<const TName *> &vpSearchList, std::vector<TName> &vAssetList, const CMenus *pMenus, const char *pFolder)
{
	vpSearchList.clear();
	int ListSize = vAssetList.size();
	for(int i = 0; i < ListSize; ++i)
	{
		const TName *pAsset = &vAssetList[i];

		// filter quick search
		if(!AssetMatchesFilter(pAsset, pMenus, pFolder))
			continue;

		vpSearchList.push_back(pAsset);
	}
	SortAssetSearchList(vpSearchList, pMenus, pFolder);
	return vAssetList.size();
}

// Freedom: a name that is edited in place is saved by a click anywhere else
static bool ClickedOutside(const CUi *pUi, const CUIRect &Rect)
{
	return (pUi->MouseButtonClicked(0) || pUi->MouseButtonClicked(1)) && !pUi->MouseInside(&Rect);
}

void CMenus::OpenAssetTabsPopup(const char *pFolder, const char *pName)
{
	m_AssetTabsPopup.m_pMenus = this;
	str_copy(m_AssetTabsPopup.m_aFolder, pFolder);
	str_copy(m_AssetTabsPopup.m_aAsset, pName);
	const size_t Rows = 1 + m_AssetTabs[pFolder].m_vpOwn.size() + 1;
	Ui()->DoPopupMenu(&m_AssetTabsPopup, Ui()->MouseX(), Ui()->MouseY(), 190.0f, Rows * 20.0f + 10.0f, &m_AssetTabsPopup, PopupAssetTabs);
}

// Freedom: the tabs an asset is in, a click puts it in or takes it out
CUi::EPopupMenuFunctionResult CMenus::PopupAssetTabs(void *pContext, CUIRect View, bool Active)
{
	SAssetTabsPopup *pPopup = static_cast<SAssetTabsPopup *>(pContext);
	CMenus *pMenus = pPopup->m_pMenus;
	CUIRect Row;
	const auto NextRow = [&]() {
		View.HSplitTop(20.0f, &Row, &View);
		Row.HMargin(1.0f, &Row);
	};

	NextRow();
	const bool Favorite = pMenus->IsAssetFavorite(pPopup->m_aFolder, pPopup->m_aAsset);
	if(pMenus->DoButton_CheckBox(&pPopup->m_FavoriteButton, AssetsText("Избранное", "Favorites"), Favorite, &Row))
		pMenus->SetAssetFavorite(pPopup->m_aFolder, pPopup->m_aAsset, !Favorite);

	for(const auto &pOwn : pMenus->m_AssetTabs[pPopup->m_aFolder].m_vpOwn)
	{
		NextRow();
		const bool Inside = pOwn->m_Assets.contains(pPopup->m_aAsset);
		if(pMenus->DoButton_CheckBox(&pOwn->m_PopupButton, pOwn->m_Name.c_str(), Inside, &Row))
		{
			if(Inside)
				pOwn->m_Assets.erase(pPopup->m_aAsset);
			else
				pOwn->m_Assets.insert(pPopup->m_aAsset);
			InvalidateAssetLists();
		}
	}

	NextRow();
	const bool Full = pMenus->m_AssetTabs[pPopup->m_aFolder].m_vpOwn.size() >= MAX_OWN_ASSET_TABS;
	if(pMenus->Ui()->DoButton_PopupMenu(&pPopup->m_NewButton, AssetsText("+ В новую вкладку", "+ To a new tab"), &Row, 12.0f, TEXTALIGN_ML, 3.0f, false, !Full))
	{
		if(SAssetTab *pTab = pMenus->AddNewAssetTab(pPopup->m_aFolder))
		{
			pTab->m_Assets.insert(pPopup->m_aAsset);
			InvalidateAssetLists();
		}
		return CUi::POPUP_CLOSE_CURRENT;
	}
	return CUi::POPUP_KEEP_OPEN;
}

void CMenus::OpenAssetTabPopup(const char *pFolder, SAssetTab *pTab)
{
	m_AssetTabPopup.m_pMenus = this;
	str_copy(m_AssetTabPopup.m_aFolder, pFolder);
	m_AssetTabPopup.m_pTab = pTab;
	m_AssetTabPopup.m_ConfirmDelete = false;
	Ui()->DoPopupMenu(&m_AssetTabPopup, Ui()->MouseX(), Ui()->MouseY(), 190.0f, 2 * 20.0f + 10.0f, &m_AssetTabPopup, PopupAssetTab);
}

// Freedom: the menu of an own tab
CUi::EPopupMenuFunctionResult CMenus::PopupAssetTab(void *pContext, CUIRect View, bool Active)
{
	SAssetTabsPopup *pPopup = static_cast<SAssetTabsPopup *>(pContext);
	CMenus *pMenus = pPopup->m_pMenus;
	CUIRect Row;
	View.HSplitTop(20.0f, &Row, &View);
	Row.HMargin(1.0f, &Row);
	if(pMenus->Ui()->DoButton_PopupMenu(&pPopup->m_RenameButton, AssetsText("Переименовать", "Rename"), &Row, 12.0f, TEXTALIGN_ML, 3.0f))
	{
		pMenus->StartAssetTabRename(pPopup->m_aFolder, pPopup->m_pTab);
		return CUi::POPUP_CLOSE_CURRENT;
	}
	View.HSplitTop(20.0f, &Row, &View);
	Row.HMargin(1.0f, &Row);
	// an empty tab goes at once, one with assets asks first (the assets themselves always stay)
	const char *pDelete = pPopup->m_ConfirmDelete ? AssetsText("Точно удалить вкладку?", "Really delete the tab?") : AssetsText("Удалить вкладку", "Delete the tab");
	if(pMenus->Ui()->DoButton_PopupMenu(&pPopup->m_DeleteButton, pDelete, &Row, 12.0f, TEXTALIGN_ML, 3.0f))
	{
		if(!pPopup->m_ConfirmDelete && !pPopup->m_pTab->m_Assets.empty())
			pPopup->m_ConfirmDelete = true;
		else
		{
			pMenus->DeleteAssetTab(pPopup->m_aFolder, pPopup->m_pTab);
			return CUi::POPUP_CLOSE_CURRENT;
		}
	}
	return CUi::POPUP_KEEP_OPEN;
}

// Freedom: the row with the tabs of a category
void CMenus::RenderAssetTabs(CUIRect &MainView, const char *pFolder)
{
	SAssetTabs &Tabs = m_AssetTabs[pFolder];
	Tabs.m_Current = std::clamp(Tabs.m_Current, 0, NUM_FIXED_ASSET_TABS + (int)Tabs.m_vpOwn.size() - 1);
	const int OldTab = Tabs.m_Current;

	// a name that is being edited takes Enter (save) and Escape (cancel) before the list does
	bool RenameSubmit = false;
	bool RenameCancel = false;
	bool RenameDrawn = false;
	if(m_pAssetTabRename && m_AssetTabRenameInput.IsActive())
	{
		RenameSubmit = Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER);
		RenameCancel = Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE);
		for(const CUi::EHotkey Hotkey : {CUi::HOTKEY_UP, CUi::HOTKEY_DOWN, CUi::HOTKEY_PAGE_UP, CUi::HOTKEY_PAGE_DOWN})
			Ui()->ConsumeHotkey(Hotkey);
	}

	constexpr float Height = 24.0f;
	constexpr float Spacing = 4.0f;
	const float FontSize = CUi::MenuRedesign() ? 13.0f : 16.0f; // the size DoButton_MenuTab picks for this height
	CUIRect Row, Button;
	MainView.HSplitTop(6.0f, nullptr, &MainView);
	MainView.HSplitTop(Height, &Row, &MainView);
	const float RowWidth = Row.w;
	const auto NextButton = [&](float Width) {
		if(Width > Row.w && Row.w < RowWidth)
		{
			MainView.HSplitTop(Spacing, nullptr, &MainView);
			MainView.HSplitTop(Height, &Row, &MainView);
		}
		Row.VSplitLeft(Width, &Button, &Row);
		Row.VSplitLeft(Spacing, nullptr, &Row);
	};
	const auto TabWidth = [&](const char *pName) {
		return std::clamp(TextRender()->TextWidth(FontSize, pName) + 30.0f, 60.0f, 200.0f);
	};

	static CButtonContainer s_aFixedTabs[NUMBER_OF_ASSETS_TABS][NUM_FIXED_ASSET_TABS];
	const char *apFixedNames[NUM_FIXED_ASSET_TABS] = {AssetsText("Все", "All"), AssetsText("Избранное", "Favorites")};
	for(int Tab = 0; Tab < NUM_FIXED_ASSET_TABS; ++Tab)
	{
		NextButton(TabWidth(apFixedNames[Tab]));
		if(DoButton_MenuTab(&s_aFixedTabs[s_CurCustomTab][Tab], apFixedNames[Tab], Tabs.m_Current == Tab, &Button, IGraphics::CORNER_ALL, nullptr, nullptr, nullptr, nullptr, 4.0f))
			Tabs.m_Current = Tab;
	}
	for(size_t i = 0; i < Tabs.m_vpOwn.size(); ++i)
	{
		SAssetTab *pTab = Tabs.m_vpOwn[i].get();
		const int Index = NUM_FIXED_ASSET_TABS + (int)i;
		if(m_pAssetTabRename == pTab)
		{
			NextButton(std::max(TabWidth(m_AssetTabRenameInput.GetString()), 140.0f));
			Ui()->DoEditBox(&m_AssetTabRenameInput, &Button, FontSize);
			RenameDrawn = true;
			if(m_AssetTabRenameInput.IsActive())
				m_AssetTabRenameActivated = true;
			if(ClickedOutside(Ui(), Button))
				RenameSubmit = true;
			continue;
		}
		NextButton(TabWidth(pTab->m_Name.c_str()));
		if(DoButton_MenuTab(&pTab->m_Button, pTab->m_Name.c_str(), Tabs.m_Current == Index, &Button, IGraphics::CORNER_ALL, nullptr, nullptr, nullptr, nullptr, 4.0f))
			Tabs.m_Current = Index;
		GameClient()->m_Tooltips.DoToolTip(&pTab->m_Button, &Button, AssetsText("Правая кнопка мыши: переименовать или удалить", "Right mouse button: rename or delete"));
		if(Ui()->HotItem() == &pTab->m_Button && Ui()->MouseButtonClicked(1))
			OpenAssetTabPopup(pFolder, pTab);
	}
	if(Tabs.m_vpOwn.size() < MAX_OWN_ASSET_TABS)
	{
		static CButtonContainer s_AddTab;
		NextButton(Height);
		CUIRect AddButton;
		Button.Margin(2.0f, &AddButton);
		if(Ui()->DoButton_FontIcon(&s_AddTab, FontIcon::PLUS, 0, &AddButton, BUTTONFLAG_LEFT))
		{
			if(AddNewAssetTab(pFolder))
				Tabs.m_Current = NUM_FIXED_ASSET_TABS + (int)Tabs.m_vpOwn.size() - 1;
		}
		GameClient()->m_Tooltips.DoToolTip(&s_AddTab, &AddButton, AssetsText("Новая вкладка", "New tab"));
	}

	// the end of the renaming: Enter or a click elsewhere saves, Escape cancels
	if(m_pAssetTabRename)
	{
		if(RenameCancel)
			FinishAssetTabRename(false);
		else if(RenameSubmit)
			FinishAssetTabRename(true);
		else if(m_AssetTabRenameStarting)
			m_AssetTabRenameStarting = false;
		else if(!RenameDrawn || (m_AssetTabRenameActivated && !m_AssetTabRenameInput.IsActive()))
			FinishAssetTabRename(true);
	}
	if(Tabs.m_Current != OldTab)
		InvalidateAssetLists();
}

void CMenus::RenderSettingsAssets(CUIRect MainView)
{
	CUIRect TabBar, CustomList, QuickSearch, DirectoryButton, ReloadButton;

	// Freedom menu redesign: bigger tabs (taller pills with a larger label)
	const bool Redesign = CUi::MenuRedesign();
	MainView.HSplitTop(Redesign ? 32.0f : 20.0f, &TabBar, &MainView);
	if(Redesign)
		MainView.HSplitTop(4.0f, nullptr, &MainView);
	const float TabWidth = TabBar.w / (float)NUMBER_OF_ASSETS_TABS;
	static CButtonContainer s_aPageTabs[NUMBER_OF_ASSETS_TABS] = {};
	const char *apTabNames[NUMBER_OF_ASSETS_TABS] = {
		Localize("Entities"),
		Localize("Game"),
		Localize("Emoticons"),
		Localize("Particles"),
		Localize("HUD"),
		Localize("Extras"),
		AssetsText("Стрелки", "Arrows"),
		AssetsText("Звуки", "Sounds"),
		str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? "Каталог" : Localize("Catalog")};

	for(int Tab = ASSETS_TAB_ENTITIES; Tab < NUMBER_OF_ASSETS_TABS; ++Tab)
	{
		CUIRect Button;
		TabBar.VSplitLeft(TabWidth, &Button, &TabBar);
		const int Corners = Tab == ASSETS_TAB_ENTITIES ? IGraphics::CORNER_L : (Tab == NUMBER_OF_ASSETS_TABS - 1 ? IGraphics::CORNER_R : IGraphics::CORNER_NONE);
		if(DoButton_MenuTab(&s_aPageTabs[Tab], apTabNames[Tab], s_CurCustomTab == Tab, &Button, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
		{
			// Freedom: free catalog thumbnails when leaving the catalog tab
			if(s_CurCustomTab == ASSETS_TAB_CATALOG && Tab != ASSETS_TAB_CATALOG)
				ReleaseAssetCatalogTextures();
			s_CurCustomTab = Tab;
		}
	}

	// Freedom: the catalog tab browses teedata.net instead of a local folder
	if(s_CurCustomTab == ASSETS_TAB_CATALOG)
	{
		MainView.HSplitTop(10.0f, nullptr, &MainView);
		RenderAssetCatalog(MainView);
		return;
	}

	auto LoadStartTime = time_get_nanoseconds();
	SMenuAssetScanUser User;
	User.m_pUser = this;
	User.m_LoadedFunc = [&]() {
		if(time_get_nanoseconds() - LoadStartTime > 500ms)
			RenderLoading(Localize("Loading assets"), "", 0);
	};
	if(s_CurCustomTab == ASSETS_TAB_ENTITIES)
	{
		if(m_vEntitiesList.empty())
		{
			SCustomEntities EntitiesItem;
			str_copy(EntitiesItem.m_aName, "default");
			LoadEntities(&EntitiesItem, &User);
			m_vEntitiesList.push_back(EntitiesItem);

			// load entities
			Storage()->ListDirectory(IStorage::TYPE_ALL, "assets/entities", EntitiesScan, &User);
			std::sort(m_vEntitiesList.begin(), m_vEntitiesList.end());
		}
		if(m_vEntitiesList.size() != gs_aCustomListSize[s_CurCustomTab])
			gs_aInitCustomList[s_CurCustomTab] = true;
	}
	else if(s_CurCustomTab == ASSETS_TAB_GAME)
	{
		InitAssetList(m_vGameList, "assets/game", "game", GameScan, Graphics(), Storage(), &User);
	}
	else if(s_CurCustomTab == ASSETS_TAB_EMOTICONS)
	{
		InitAssetList(m_vEmoticonList, "assets/emoticons", "emoticons", EmoticonsScan, Graphics(), Storage(), &User);
	}
	else if(s_CurCustomTab == ASSETS_TAB_PARTICLES)
	{
		InitAssetList(m_vParticlesList, "assets/particles", "particles", ParticlesScan, Graphics(), Storage(), &User);
	}
	else if(s_CurCustomTab == ASSETS_TAB_HUD)
	{
		InitAssetList(m_vHudList, "assets/hud", "hud", HudScan, Graphics(), Storage(), &User);
	}
	else if(s_CurCustomTab == ASSETS_TAB_EXTRAS)
	{
		InitAssetList(m_vExtrasList, "assets/extras", "extras", ExtrasScan, Graphics(), Storage(), &User);
	}
	else if(s_CurCustomTab == ASSETS_TAB_ARROW)
	{
		InitAssetList(m_vArrowList, "assets/arrow", "arrow", ArrowScan, Graphics(), Storage(), &User);
	}
	else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
	{
		if(m_vAudioList.empty())
		{
			SCustomAudio AudioItem;
			str_copy(AudioItem.m_aName, "default");
			m_vAudioList.push_back(AudioItem);
			Storage()->ListDirectory(IStorage::TYPE_ALL, "assets/audio", AudioScan, &User);
			std::sort(m_vAudioList.begin(), m_vAudioList.end());
		}
		if(m_vAudioList.size() != gs_aCustomListSize[s_CurCustomTab])
			gs_aInitCustomList[s_CurCustomTab] = true;
	}
	else
	{
		dbg_assert_failed("Invalid s_CurCustomTab: %d", s_CurCustomTab);
	}

	RenderAssetTabs(MainView, AssetTabFolder(s_CurCustomTab));
	MainView.HSplitTop(10.0f, nullptr, &MainView);

	// skin selector
	MainView.HSplitTop(MainView.h - 10.0f - ms_ButtonHeight, &CustomList, &MainView);
	if(gs_aInitCustomList[s_CurCustomTab])
	{
		int ListSize = 0;
		if(s_CurCustomTab == ASSETS_TAB_ENTITIES)
		{
			gs_vpSearchEntitiesList.clear();
			ListSize = m_vEntitiesList.size();
			for(int i = 0; i < ListSize; ++i)
			{
				const SCustomEntities *pEntity = &m_vEntitiesList[i];

				// filter quick search
				if(!AssetMatchesFilter(pEntity, this, AssetTabFolder(ASSETS_TAB_ENTITIES)))
					continue;

				gs_vpSearchEntitiesList.push_back(pEntity);
			}
			SortAssetSearchList(gs_vpSearchEntitiesList, this, AssetTabFolder(ASSETS_TAB_ENTITIES));
		}
		else if(s_CurCustomTab == ASSETS_TAB_GAME)
		{
			ListSize = InitSearchList(gs_vpSearchGamesList, m_vGameList, this, AssetTabFolder(ASSETS_TAB_GAME));
		}
		else if(s_CurCustomTab == ASSETS_TAB_EMOTICONS)
		{
			ListSize = InitSearchList(gs_vpSearchEmoticonsList, m_vEmoticonList, this, AssetTabFolder(ASSETS_TAB_EMOTICONS));
		}
		else if(s_CurCustomTab == ASSETS_TAB_PARTICLES)
		{
			ListSize = InitSearchList(gs_vpSearchParticlesList, m_vParticlesList, this, AssetTabFolder(ASSETS_TAB_PARTICLES));
		}
		else if(s_CurCustomTab == ASSETS_TAB_HUD)
		{
			ListSize = InitSearchList(gs_vpSearchHudList, m_vHudList, this, AssetTabFolder(ASSETS_TAB_HUD));
		}
		else if(s_CurCustomTab == ASSETS_TAB_EXTRAS)
		{
			ListSize = InitSearchList(gs_vpSearchExtrasList, m_vExtrasList, this, AssetTabFolder(ASSETS_TAB_EXTRAS));
		}
		else if(s_CurCustomTab == ASSETS_TAB_ARROW)
		{
			ListSize = InitSearchList(gs_vpSearchArrowList, m_vArrowList, this, AssetTabFolder(ASSETS_TAB_ARROW));
		}
		else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
		{
			ListSize = InitSearchList(gs_vpSearchAudioList, m_vAudioList, this, AssetTabFolder(ASSETS_TAB_AUDIO));
		}
		gs_aInitCustomList[s_CurCustomTab] = false;
		gs_aCustomListSize[s_CurCustomTab] = ListSize;
	}

	int OldSelected = -1;
	float Margin = 10;
	float TextureWidth = 150;
	float TextureHeight = 150;

	size_t SearchListSize = 0;

	if(s_CurCustomTab == ASSETS_TAB_ENTITIES)
	{
		SearchListSize = gs_vpSearchEntitiesList.size();
	}
	else if(s_CurCustomTab == ASSETS_TAB_GAME)
	{
		SearchListSize = gs_vpSearchGamesList.size();
		TextureHeight = 75;
	}
	else if(s_CurCustomTab == ASSETS_TAB_EMOTICONS)
	{
		SearchListSize = gs_vpSearchEmoticonsList.size();
	}
	else if(s_CurCustomTab == ASSETS_TAB_PARTICLES)
	{
		SearchListSize = gs_vpSearchParticlesList.size();
	}
	else if(s_CurCustomTab == ASSETS_TAB_HUD)
	{
		SearchListSize = gs_vpSearchHudList.size();
	}
	else if(s_CurCustomTab == ASSETS_TAB_EXTRAS)
	{
		SearchListSize = gs_vpSearchExtrasList.size();
	}
	else if(s_CurCustomTab == ASSETS_TAB_ARROW)
	{
		SearchListSize = gs_vpSearchArrowList.size();
		TextureWidth = 100;
		TextureHeight = 100;
	}
	else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
	{
		SearchListSize = gs_vpSearchAudioList.size();
		TextureHeight = 60;
	}

	// Freedom: a name being edited in place takes Enter (save) and Escape (cancel) before the list does
	// (Enter would apply the selected asset, the arrows would select another one while typing)
	bool RenameSubmit = false;
	bool RenameCancel = false;
	bool RenameDrawn = false;
	if(m_aAssetRenameName[0] != '\0' && m_AssetRenameInput.IsActive())
	{
		RenameSubmit = Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER);
		RenameCancel = Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE);
		for(const CUi::EHotkey Hotkey : {CUi::HOTKEY_UP, CUi::HOTKEY_DOWN, CUi::HOTKEY_PAGE_UP, CUi::HOTKEY_PAGE_DOWN})
			Ui()->ConsumeHotkey(Hotkey);
	}

	static CListBox s_ListBox;
	s_ListBox.DoStart(TextureHeight + 15.0f + 10.0f + Margin, SearchListSize, CustomList.w / (Margin + TextureWidth), 1, OldSelected, &CustomList, false);
	for(size_t i = 0; i < SearchListSize; ++i)
	{
		const SCustomItem *pItem = GetCustomItem(s_CurCustomTab, i);
		if(pItem == nullptr)
			continue;

		if(s_CurCustomTab == ASSETS_TAB_ENTITIES)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetsEntities) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_GAME)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetGame) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_EMOTICONS)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetEmoticons) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_PARTICLES)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetParticles) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_HUD)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetHud) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_EXTRAS)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetExtras) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_ARROW)
		{
			if(str_comp(pItem->m_aName, g_Config.m_ClAssetArrow) == 0)
				OldSelected = i;
		}
		else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
		{
			if(str_comp(pItem->m_aName, g_Config.m_SndPack) == 0)
				OldSelected = i;
		}

		const CListboxItem Item = s_ListBox.DoNextItem(pItem, OldSelected >= 0 && (size_t)OldSelected == i);
		CUIRect ItemRect = Item.m_Rect;
		ItemRect.Margin(Margin / 2, &ItemRect);
		if(!Item.m_Visible)
			continue;

		CUIRect TextureRect;
		ItemRect.HSplitTop(15, &ItemRect, &TextureRect);
		TextureRect.HSplitTop(10, nullptr, &TextureRect);
		const char *pFolder = AssetTabFolder(s_CurCustomTab);
		const char *pShownName = AssetDisplayName(pFolder, pItem->m_aName);
		const bool Renaming = m_aAssetRenameName[0] != '\0' && str_comp(m_aAssetRenameFolder, pFolder) == 0 && str_comp(m_aAssetRenameName, pItem->m_aName) == 0;
		if(Renaming)
		{
			// the name itself is the text field, underlined while it is edited
			Ui()->DoEditBox(&m_AssetRenameInput, &ItemRect, ItemRect.h - 2, IGraphics::CORNER_NONE, {}, true);
			RenameDrawn = true;
			if(m_AssetRenameInput.IsActive())
				m_AssetRenameActivated = true;
			if(ClickedOutside(Ui(), ItemRect))
				RenameSubmit = true;
		}
		else
			Ui()->DoLabel(&ItemRect, pShownName, ItemRect.h - 2, TEXTALIGN_MC);
		if(pItem->m_RenderTexture.IsValid())
		{
			Graphics()->WrapClamp();
			Graphics()->TextureSet(pItem->m_RenderTexture);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1, 1, 1, 1);
			IGraphics::CQuadItem QuadItem(TextureRect.x + (TextureRect.w - TextureWidth) / 2, TextureRect.y + (TextureRect.h - TextureHeight) / 2, TextureWidth, TextureHeight);
			Graphics()->QuadsDrawTL(&QuadItem, 1);
			Graphics()->QuadsEnd();
			Graphics()->WrapNormal();
		}
		else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
		{
			// a sound pack has no picture: a big note instead
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
			TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.7f));
			Ui()->DoLabel(&TextureRect, str_comp(pItem->m_aName, "default") == 0 ? FontIcon::HEADPHONES : FontIcon::MUSIC, 36.0f, TEXTALIGN_MC);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
			TextRender()->SetRenderFlags(0);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		}

		// Freedom: favorite star (top right) and rename pencil (top left); both show up while the
		// tile is hovered, a favorite keeps its star
		{
			CUIRect FavoriteIcon, RenameIcon;
			Item.m_Rect.HSplitTop(20.0f, &FavoriteIcon, nullptr);
			FavoriteIcon.VSplitRight(20.0f, &RenameIcon, &FavoriteIcon);
			RenameIcon.VSplitLeft(20.0f, &RenameIcon, nullptr);

			const bool Favorite = IsAssetFavorite(pFolder, pItem->m_aName);
			if(DoButton_Favorite(&pItem->m_FavoriteButtonId, pItem, Favorite, &FavoriteIcon))
				SetAssetFavorite(pFolder, pItem->m_aName, !Favorite);
			GameClient()->m_Tooltips.DoToolTip(&pItem->m_FavoriteButtonId, &FavoriteIcon, Favorite ? AssetsText("Убрать из избранного", "Remove from favorites") : AssetsText("В избранное (своя вкладка, а в общем списке вверху)", "Add to favorites (an own tab, and first in the full list)"));

			// the folder below the star: the own tabs of the asset, also with the right mouse button
			CUIRect TabsIcon;
			Item.m_Rect.HSplitTop(20.0f, nullptr, &TabsIcon);
			TabsIcon.HSplitTop(20.0f, &TabsIcon, nullptr);
			TabsIcon.VSplitRight(20.0f, nullptr, &TabsIcon);
			if(Ui()->HotItem() == pItem || Ui()->HotItem() == &pItem->m_TabsButtonId)
			{
				const bool Hot = Ui()->HotItem() == &pItem->m_TabsButtonId;
				CUIRect Background;
				TabsIcon.Margin(1.0f, &Background);
				Background.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, Hot ? 0.7f : 0.45f), IGraphics::CORNER_ALL, 4.0f);
				TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
				TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
				TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, Hot ? 1.0f : 0.7f));
				SLabelProperties Props;
				Props.m_MaxWidth = TabsIcon.w;
				Ui()->DoLabel(&TabsIcon, FontIcon::FOLDER, 10.0f, TEXTALIGN_MC, Props);
				TextRender()->TextColor(TextRender()->DefaultTextColor());
				TextRender()->SetRenderFlags(0);
				TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			}
			if(Ui()->HotItem() == pItem && Ui()->MouseButtonClicked(1))
				OpenAssetTabsPopup(pFolder, pItem->m_aName);
			if(Ui()->DoButtonLogic(&pItem->m_TabsButtonId, 0, &TabsIcon, BUTTONFLAG_LEFT))
				OpenAssetTabsPopup(pFolder, pItem->m_aName);
			GameClient()->m_Tooltips.DoToolTip(&pItem->m_TabsButtonId, &TabsIcon, AssetsText("Положить в свою вкладку", "Put into an own tab"));

			if(!Renaming && (Ui()->HotItem() == pItem || Ui()->HotItem() == &pItem->m_RenameButtonId))
			{
				TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
				TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
				TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, Ui()->HotItem() == &pItem->m_RenameButtonId ? 1.0f : 0.6f));
				SLabelProperties Props;
				Props.m_MaxWidth = RenameIcon.w;
				Ui()->DoLabel(&RenameIcon, FontIcon::PENCIL, 11.0f, TEXTALIGN_MC, Props);
				TextRender()->TextColor(TextRender()->DefaultTextColor());
				TextRender()->SetRenderFlags(0);
				TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			}
			if(!Renaming)
			{
				if(Ui()->DoButtonLogic(&pItem->m_RenameButtonId, 0, &RenameIcon, BUTTONFLAG_LEFT))
					StartAssetRename(pFolder, pItem->m_aName);
				GameClient()->m_Tooltips.DoToolTip(&pItem->m_RenameButtonId, &RenameIcon, AssetsText("Переименовать прямо здесь: Enter сохраняет, Esc отменяет, пустое имя вернёт имя файла (сам файл не меняется)", "Rename right here: Enter saves, Esc cancels, an empty name restores the file name (the file stays the same)"));

				// a renamed asset shows its file name when hovered
				if(pShownName != pItem->m_aName)
					GameClient()->m_Tooltips.DoToolTip(pItem, &Item.m_Rect, pItem->m_aName);
			}
		}
	}

	const int NewSelected = s_ListBox.DoEnd();

	// Freedom: how to fill a tab that is still empty
	if(SearchListSize == 0 && s_aFilterInputs[s_CurCustomTab].IsEmpty())
	{
		const bool Favorites = m_AssetTabs[AssetTabFolder(s_CurCustomTab)].m_Current == ASSET_TAB_FAVORITES;
		Ui()->DoLabel(&CustomList, Favorites ? AssetsText("Здесь пока пусто: во вкладке «Все» наведи на ассет и нажми на звёздочку", "Nothing here yet: hover an asset in the tab \"All\" and click on the star") : AssetsText("Здесь пока пусто: во вкладке «Все» наведи на ассет и нажми на папку", "Nothing here yet: hover an asset in the tab \"All\" and click on the folder"), 14.0f, TEXTALIGN_MC);
	}

	// Freedom: the end of an in place rename: Enter or a click elsewhere saves, Escape cancels; the name
	// is also saved when its tile is gone (another tab, scrolled away)
	if(m_aAssetRenameName[0] != '\0')
	{
		if(RenameCancel)
			FinishAssetRename(false);
		else if(RenameSubmit)
			FinishAssetRename(true);
		else if(m_AssetRenameStarting)
			m_AssetRenameStarting = false;
		else if(!RenameDrawn || (m_AssetRenameActivated && !m_AssetRenameInput.IsActive()))
			FinishAssetRename(true);
	}

	if(OldSelected != NewSelected)
	{
		if(GetCustomItem(s_CurCustomTab, NewSelected)->m_aName[0] != '\0')
		{
			if(s_CurCustomTab == ASSETS_TAB_ENTITIES)
			{
				str_copy(g_Config.m_ClAssetsEntities, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->m_MapImages.ChangeEntitiesPath(GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
			}
			else if(s_CurCustomTab == ASSETS_TAB_GAME)
			{
				str_copy(g_Config.m_ClAssetGame, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->LoadGameSkin(g_Config.m_ClAssetGame);
			}
			else if(s_CurCustomTab == ASSETS_TAB_EMOTICONS)
			{
				str_copy(g_Config.m_ClAssetEmoticons, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->LoadEmoticonsSkin(g_Config.m_ClAssetEmoticons);
			}
			else if(s_CurCustomTab == ASSETS_TAB_PARTICLES)
			{
				str_copy(g_Config.m_ClAssetParticles, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->LoadParticlesSkin(g_Config.m_ClAssetParticles);
			}
			else if(s_CurCustomTab == ASSETS_TAB_HUD)
			{
				str_copy(g_Config.m_ClAssetHud, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->LoadHudSkin(g_Config.m_ClAssetHud);
			}
			else if(s_CurCustomTab == ASSETS_TAB_EXTRAS)
			{
				str_copy(g_Config.m_ClAssetExtras, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->LoadExtrasSkin(g_Config.m_ClAssetExtras);
			}
			else if(s_CurCustomTab == ASSETS_TAB_ARROW)
			{
				str_copy(g_Config.m_ClAssetArrow, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->LoadArrowAsset(g_Config.m_ClAssetArrow);
			}
			else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
			{
				str_copy(g_Config.m_SndPack, GetCustomItem(s_CurCustomTab, NewSelected)->m_aName);
				GameClient()->m_Sounds.ReloadSamples();
			}
		}
	}

	// Quick search
	MainView.HSplitBottom(ms_ButtonHeight, &MainView, &QuickSearch);
	QuickSearch.VSplitLeft(220.0f, &QuickSearch, &DirectoryButton);
	QuickSearch.HSplitTop(5.0f, nullptr, &QuickSearch);
	if(Ui()->DoEditBox_Search(&s_aFilterInputs[s_CurCustomTab], &QuickSearch, 14.0f, !Ui()->IsPopupOpen() && !GameClient()->m_GameConsole.IsActive()))
	{
		gs_aInitCustomList[s_CurCustomTab] = true;
	}

	DirectoryButton.HSplitTop(5.0f, nullptr, &DirectoryButton);
	CUIRect InvisibleHook;
	DirectoryButton.VSplitRight(175.0f, &InvisibleHook, &DirectoryButton);
	if(s_CurCustomTab == ASSETS_TAB_GAME)
	{
		// Freedom: the hook belongs to the textures of the game
		const char *pLabel = AssetsText("Невидимый хук", "Invisible hook");
		InvisibleHook.VSplitRight(10.0f, &InvisibleHook, nullptr);
		InvisibleHook.VSplitRight(std::min(InvisibleHook.w, InvisibleHook.h + 10.0f + TextRender()->TextWidth(InvisibleHook.h * CUi::ms_FontmodHeight, pLabel)), nullptr, &InvisibleHook);
		if(DoButton_CheckBox(&g_Config.m_FcInvisibleHook, pLabel, g_Config.m_FcInvisibleHook, &InvisibleHook))
			g_Config.m_FcInvisibleHook ^= 1;
	}
	DirectoryButton.VSplitRight(25.0f, &DirectoryButton, &ReloadButton);
	DirectoryButton.VSplitRight(10.0f, &DirectoryButton, nullptr);
	static CButtonContainer s_AssetsDirId;
	if(DoButton_Menu(&s_AssetsDirId, Localize("Assets directory"), 0, &DirectoryButton))
	{
		char aBuf[IO_MAX_PATH_LENGTH];
		char aBufFull[IO_MAX_PATH_LENGTH + 7];
		if(s_CurCustomTab == ASSETS_TAB_ENTITIES)
			str_copy(aBufFull, "assets/entities");
		else if(s_CurCustomTab == ASSETS_TAB_GAME)
			str_copy(aBufFull, "assets/game");
		else if(s_CurCustomTab == ASSETS_TAB_EMOTICONS)
			str_copy(aBufFull, "assets/emoticons");
		else if(s_CurCustomTab == ASSETS_TAB_PARTICLES)
			str_copy(aBufFull, "assets/particles");
		else if(s_CurCustomTab == ASSETS_TAB_HUD)
			str_copy(aBufFull, "assets/hud");
		else if(s_CurCustomTab == ASSETS_TAB_EXTRAS)
			str_copy(aBufFull, "assets/extras");
		else if(s_CurCustomTab == ASSETS_TAB_ARROW)
			str_copy(aBufFull, "assets/arrow");
		else if(s_CurCustomTab == ASSETS_TAB_AUDIO)
			str_copy(aBufFull, "assets/audio");
		Storage()->GetCompletePath(IStorage::TYPE_SAVE, aBufFull, aBuf, sizeof(aBuf));
		Storage()->CreateFolder("assets", IStorage::TYPE_SAVE);
		Storage()->CreateFolder(aBufFull, IStorage::TYPE_SAVE);
		Client()->ViewFile(aBuf);
	}
	GameClient()->m_Tooltips.DoToolTip(&s_AssetsDirId, &DirectoryButton, Localize("Open the directory to add custom assets"));

	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
	static CButtonContainer s_AssetsReloadBtnId;
	if(DoButton_Menu(&s_AssetsReloadBtnId, FontIcon::ARROW_ROTATE_RIGHT, 0, &ReloadButton) || Input()->KeyPress(KEY_F5) || (Input()->KeyPress(KEY_R) && Input()->ModifierIsPressed()))
	{
		ClearCustomItems(s_CurCustomTab);
	}
	TextRender()->SetRenderFlags(0);
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
}

void CMenus::ConchainAssetsEntities(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetsEntities) != 0)
		{
			pThis->GameClient()->m_MapImages.ChangeEntitiesPath(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainAssetGame(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetGame) != 0)
		{
			pThis->GameClient()->LoadGameSkin(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainAssetParticles(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetParticles) != 0)
		{
			pThis->GameClient()->LoadParticlesSkin(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainAssetEmoticons(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetEmoticons) != 0)
		{
			pThis->GameClient()->LoadEmoticonsSkin(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainAssetHud(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetHud) != 0)
		{
			pThis->GameClient()->LoadHudSkin(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainAssetExtras(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetExtras) != 0)
		{
			pThis->GameClient()->LoadExtrasSkin(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainAssetArrow(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	if(pResult->NumArguments() == 1)
	{
		const char *pArg = pResult->GetString(0);
		if(str_comp(pArg, g_Config.m_ClAssetArrow) != 0)
		{
			pThis->GameClient()->LoadArrowAsset(pArg);
		}
	}

	pfnCallback(pResult, pCallbackUserData);
}

void CMenus::ConchainSndPack(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	CMenus *pThis = (CMenus *)pUserData;
	char aOldPack[sizeof(g_Config.m_SndPack)];
	str_copy(aOldPack, g_Config.m_SndPack);
	pfnCallback(pResult, pCallbackUserData);
	// the sounds are loaded in CSounds::OnInit; later a changed pack loads them again
	if(pResult->NumArguments() == 1 && str_comp(aOldPack, g_Config.m_SndPack) != 0)
		pThis->GameClient()->m_Sounds.ReloadSamples();
}
