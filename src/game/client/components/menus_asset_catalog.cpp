// Freedom Client: in-client asset catalog backed by teedata.net
// (Settings -> Assets -> Catalog). Content on teedata.net is licensed CC BY 4.0.

#include "menus.h"

#include <base/math.h>
#include <base/mem.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/http.h>
#include <engine/shared/config.h>
#include <engine/shared/json.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/lineinput.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <vector>

using namespace std::chrono_literals;

namespace
{
constexpr const char *CATALOG_API_URL = "https://teedata.net/api";
constexpr const char *CATALOG_FILES_URL = "https://teedata.net/databasev2";
constexpr const char *CATALOG_CACHE_DIR = "freedom_catalog_cache";
constexpr int CATALOG_PAGE_SIZE = 30;
constexpr int CATALOG_MAX_THUMB_REQUESTS = 6;
constexpr int CATALOG_MAX_THUMB_LOADS_PER_FRAME = 4;
constexpr auto CATALOG_SEARCH_DEBOUNCE = 450ms;

const char *CatalogText(const char *pRussian, const char *pEnglish)
{
	return str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? pRussian : pEnglish;
}

struct SCatalogCategory
{
	const char *m_pApiType; // teedata.net type
	const char *m_pAssetFolder; // folder below "assets/"
	const char *m_pNameRu;
	const char *m_pNameEn;
};

enum
{
	CATALOG_CATEGORY_GAME = 0,
	CATALOG_CATEGORY_EMOTICONS,
	CATALOG_CATEGORY_PARTICLES,
	CATALOG_CATEGORY_ENTITIES,
	NUM_CATALOG_CATEGORIES,
};

const SCatalogCategory gs_aCatalogCategories[NUM_CATALOG_CATEGORIES] = {
	{"gameskin", "game", "Ганпаки (game)", "Game (gunpacks)"},
	{"emoticon", "emoticons", "Эмоции", "Emoticons"},
	{"particle", "particles", "Частицы", "Particles"},
	{"entity", "entities", "Энтити", "Entities"},
};

// Turns a teedata name into a safe file name (also used as the config value)
void SanitizeAssetName(const char *pIn, int Id, char *pOut, size_t OutSize)
{
	const size_t MaxLen = std::min<size_t>(OutSize - 1, 40);
	size_t Len = 0;
	for(const char *p = pIn; *p && Len < MaxLen; ++p)
	{
		const unsigned char c = (unsigned char)*p;
		const bool Safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
		const char Out = Safe ? (char)c : '_';
		// collapse runs of '_' and skip leading '_'
		if(Out == '_' && (Len == 0 || pOut[Len - 1] == '_'))
			continue;
		pOut[Len++] = Out;
	}
	while(Len > 0 && pOut[Len - 1] == '_')
		--Len;
	pOut[Len] = '\0';

	if(Len == 0)
		str_format(pOut, OutSize, "teedata_%d", Id);
	else if(str_comp_nocase(pOut, "default") == 0)
		str_copy(pOut, "default_teedata", OutSize);
}

bool IsSafeRemotePath(const char *pPath)
{
	if(pPath == nullptr || pPath[0] != '/' || str_find(pPath, ".."))
		return false;
	for(const char *p = pPath; *p; ++p)
	{
		const unsigned char c = (unsigned char)*p;
		if(c <= ' ' || c == '"' || c == '\\' || c == '?' || c == '#' || c == '%' || c >= 0x7f)
			return false;
	}
	return true;
}

const char *JsonStr(const json_value *pValue)
{
	return pValue->type == json_string ? json_string_get(pValue) : "";
}

int JsonInt(const json_value *pValue)
{
	return pValue->type == json_integer ? json_int_get(pValue) : 0;
}

bool HasPngSignature(const unsigned char *pData, size_t Size)
{
	static const unsigned char s_aSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
	return pData != nullptr && Size > sizeof(s_aSignature) && mem_comp(pData, s_aSignature, sizeof(s_aSignature)) == 0;
}
} // namespace

class CAssetCatalogState
{
public:
	enum class EThumbState
	{
		NONE,
		DOWNLOADING,
		READY,
		LOADED,
		FAILED,
	};

	struct SItem
	{
		int m_Id = 0;
		char m_aName[64] = "";
		char m_aFileName[48] = "";
		char m_aAuthor[64] = "";
		char m_aFilePath[192] = "";
		char m_aThumbPath[192] = "";
		int m_Width = 0;
		int m_Height = 0;
		bool m_Installed = false;
		bool m_Failed = false;

		EThumbState m_ThumbState = EThumbState::NONE;
		std::shared_ptr<IHttpRequest> m_pThumbRequest;
		IGraphics::CTextureHandle m_ThumbTexture;

		CButtonContainer m_ActionButton;
	};

	struct SDownload
	{
		int m_Category;
		char m_aFileName[48];
		std::shared_ptr<IHttpRequest> m_pRequest;
	};

	enum class EListState
	{
		IDLE,
		LOADING,
		ERROR,
	};

	// query
	int m_Category = CATALOG_CATEGORY_GAME;
	int m_ActiveCategory = -1;
	CLineInputBuffered<48> m_SearchInput;
	char m_aActiveSearch[48] = "";
	bool m_SearchDirty = false;
	std::chrono::nanoseconds m_LastSearchEdit = 0ns;

	// results
	std::vector<std::unique_ptr<SItem>> m_vpItems;
	int m_TotalCount = 0;
	int m_LoadedPage = 0;
	EListState m_ListState = EListState::IDLE;
	std::shared_ptr<IHttpRequest> m_pListRequest;
	bool m_ListAppend = false;

	std::vector<SDownload> m_vDownloads;

	// ui
	CButtonContainer m_aCategoryButtons[NUM_CATALOG_CATEGORIES];
	CButtonContainer m_RefreshButton;
	CButtonContainer m_RetryButton;
	CButtonContainer m_LoadMoreButton;
	CButtonContainer m_FolderButton;
	CScrollRegion m_ScrollRegion;

	const SDownload *FindDownload(int Category, const char *pFileName) const
	{
		for(const SDownload &Download : m_vDownloads)
			if(Download.m_Category == Category && str_comp(Download.m_aFileName, pFileName) == 0)
				return &Download;
		return nullptr;
	}

	void ReleaseThumbnails(IGraphics *pGraphics)
	{
		for(auto &pItem : m_vpItems)
		{
			if(pItem->m_pThumbRequest)
			{
				pItem->m_pThumbRequest->Abort();
				pItem->m_pThumbRequest.reset();
			}
			pGraphics->UnloadTexture(&pItem->m_ThumbTexture);
			pItem->m_ThumbTexture = IGraphics::CTextureHandle();
			if(pItem->m_ThumbState != EThumbState::FAILED)
				pItem->m_ThumbState = EThumbState::NONE;
		}
	}

	void ClearItems(IGraphics *pGraphics)
	{
		ReleaseThumbnails(pGraphics);
		m_vpItems.clear();
		m_TotalCount = 0;
		m_LoadedPage = 0;
	}
};

static void CatalogAssetPath(int Category, const char *pFileName, char *pBuf, size_t BufSize)
{
	str_format(pBuf, BufSize, "assets/%s/%s.png", gs_aCatalogCategories[Category].m_pAssetFolder, pFileName);
}

static bool CatalogIsInstalled(IStorage *pStorage, int Category, const char *pFileName)
{
	char aPath[IO_MAX_PATH_LENGTH];
	CatalogAssetPath(Category, pFileName, aPath, sizeof(aPath));
	if(pStorage->FileExists(aPath, IStorage::TYPE_ALL))
		return true;
	str_format(aPath, sizeof(aPath), "assets/%s/%s", gs_aCatalogCategories[Category].m_pAssetFolder, pFileName);
	return pStorage->FolderExists(aPath, IStorage::TYPE_ALL);
}

static char *CatalogActiveConfig(int Category)
{
	switch(Category)
	{
	case CATALOG_CATEGORY_GAME: return g_Config.m_ClAssetGame;
	case CATALOG_CATEGORY_EMOTICONS: return g_Config.m_ClAssetEmoticons;
	case CATALOG_CATEGORY_PARTICLES: return g_Config.m_ClAssetParticles;
	case CATALOG_CATEGORY_ENTITIES: return g_Config.m_ClAssetsEntities;
	}
	return nullptr;
}

void CMenus::ReleaseAssetCatalogTextures()
{
	if(m_pAssetCatalog)
		m_pAssetCatalog->ReleaseThumbnails(Graphics());
}

void CMenus::ShutdownAssetCatalog()
{
	if(!m_pAssetCatalog)
		return;
	CAssetCatalogState &State = *m_pAssetCatalog;
	if(State.m_pListRequest)
		State.m_pListRequest->Abort();
	for(auto &Download : State.m_vDownloads)
		Download.m_pRequest->Abort();
	State.m_vDownloads.clear();
	State.ClearItems(Graphics());
	m_pAssetCatalog.reset();
}

void CMenus::RenderAssetCatalog(CUIRect MainView)
{
	if(!m_pAssetCatalog)
		m_pAssetCatalog = std::make_shared<CAssetCatalogState>();
	CAssetCatalogState &State = *m_pAssetCatalog;
	const auto Now = time_get_nanoseconds();

	auto StartQuery = [&](bool Append) {
		if(State.m_pListRequest)
		{
			State.m_pListRequest->Abort();
			State.m_pListRequest.reset();
		}
		if(!Append)
		{
			State.ClearItems(Graphics());
			State.m_ActiveCategory = State.m_Category;
			str_copy(State.m_aActiveSearch, State.m_SearchInput.GetString());
			State.m_ScrollRegion.Reset();
		}
		const int Page = Append ? State.m_LoadedPage + 1 : 1;

		char aSearch[160] = "";
		if(State.m_aActiveSearch[0] != '\0')
		{
			char aEscaped[150];
			EscapeUrl(aEscaped, State.m_aActiveSearch);
			str_format(aSearch, sizeof(aSearch), "&name=%s", aEscaped);
		}
		char aUrl[256];
		str_format(aUrl, sizeof(aUrl), "%s/%s/read?page=%d&limit=%d&status=accepted%s", CATALOG_API_URL, gs_aCatalogCategories[State.m_ActiveCategory].m_pApiType, Page, CATALOG_PAGE_SIZE, aSearch);

		State.m_pListRequest = HttpGet(aUrl);
		State.m_pListRequest->Timeout(CTimeout{8000, 20000, 100, 10});
		State.m_pListRequest->MaxResponseSize(8 * 1024 * 1024);
		State.m_pListRequest->LogProgress(HTTPLOG::FAILURE);
		State.m_pListRequest->HeaderString("Accept", "application/json");
		State.m_ListAppend = Append;
		State.m_ListState = CAssetCatalogState::EListState::LOADING;
		Http()->Run(State.m_pListRequest);
	};

	// ---- first open / category change ----
	if(State.m_ActiveCategory != State.m_Category)
		StartQuery(false);

	// ---- debounced search ----
	if(State.m_SearchDirty && Now - State.m_LastSearchEdit > CATALOG_SEARCH_DEBOUNCE)
	{
		State.m_SearchDirty = false;
		if(str_comp(State.m_SearchInput.GetString(), State.m_aActiveSearch) != 0)
			StartQuery(false);
	}

	// ---- list request result ----
	if(State.m_pListRequest && State.m_pListRequest->Done())
	{
		std::shared_ptr<IHttpRequest> pRequest = State.m_pListRequest;
		State.m_pListRequest.reset();
		bool Ok = false;
		if(pRequest->State() == EHttpState::DONE)
		{
			json_value *pRoot = pRequest->ResultJson();
			if(pRoot != nullptr)
			{
				const json_value *pResult = json_object_get(pRoot, "result");
				const json_value *pItems = json_object_get(pResult, "items");
				if(pItems->type == json_array)
				{
					Ok = true;
					State.m_TotalCount = JsonInt(json_object_get(pResult, "totalCount"));
					State.m_LoadedPage = State.m_ListAppend ? State.m_LoadedPage + 1 : 1;
					const int Num = json_array_length(pItems);
					for(int i = 0; i < Num; ++i)
					{
						const json_value *pEntry = json_array_get(pItems, i);
						if(pEntry->type != json_object)
							continue;
						const int Id = JsonInt(json_object_get(pEntry, "id"));
						const char *pName = JsonStr(json_object_get(pEntry, "name"));
						const char *pFilePath = JsonStr(json_object_get(pEntry, "file_path"));
						if(pName[0] == '\0' || !IsSafeRemotePath(pFilePath) || !str_endswith_nocase(pFilePath, ".png"))
							continue;
						const bool Duplicate = std::any_of(State.m_vpItems.begin(), State.m_vpItems.end(), [Id](const auto &pItem) { return pItem->m_Id == Id; });
						if(Duplicate)
							continue;

						auto pItem = std::make_unique<CAssetCatalogState::SItem>();
						pItem->m_Id = Id;
						str_copy(pItem->m_aName, pName);
						SanitizeAssetName(pName, Id, pItem->m_aFileName, sizeof(pItem->m_aFileName));
						str_copy(pItem->m_aAuthor, JsonStr(json_object_get(json_object_get(pEntry, "author"), "name")));
						str_copy(pItem->m_aFilePath, pFilePath);
						const char *pThumbPath = JsonStr(json_object_get(pEntry, "thumbnail_path"));
						if(IsSafeRemotePath(pThumbPath))
							str_copy(pItem->m_aThumbPath, pThumbPath);
						else
							pItem->m_ThumbState = CAssetCatalogState::EThumbState::FAILED;
						pItem->m_Width = JsonInt(json_object_get(pEntry, "width"));
						pItem->m_Height = JsonInt(json_object_get(pEntry, "height"));
						pItem->m_Installed = CatalogIsInstalled(Storage(), State.m_ActiveCategory, pItem->m_aFileName);
						State.m_vpItems.push_back(std::move(pItem));
					}
				}
				json_value_free(pRoot);
			}
		}
		State.m_ListState = Ok ? CAssetCatalogState::EListState::IDLE : CAssetCatalogState::EListState::ERROR;
	}

	// ---- asset downloads ----
	for(auto It = State.m_vDownloads.begin(); It != State.m_vDownloads.end();)
	{
		if(!It->m_pRequest->Done())
		{
			++It;
			continue;
		}
		bool Ok = false;
		if(It->m_pRequest->State() == EHttpState::DONE)
		{
			unsigned char *pData = nullptr;
			size_t DataSize = 0;
			It->m_pRequest->Result(&pData, &DataSize);
			const bool Valid = HasPngSignature(pData, DataSize);
			It->m_pRequest->OnValidation(Valid);
			Ok = Valid && It->m_pRequest->State() == EHttpState::DONE;
		}

		const int Category = It->m_Category;
		for(auto &pItem : State.m_vpItems)
		{
			if(State.m_ActiveCategory == Category && str_comp(pItem->m_aFileName, It->m_aFileName) == 0)
			{
				pItem->m_Installed = Ok;
				pItem->m_Failed = !Ok;
			}
		}
		if(Ok)
			ReloadLocalAssetTab(gs_aCatalogCategories[Category].m_pAssetFolder);
		It = State.m_vDownloads.erase(It);
	}

	// ---- thumbnail requests ----
	int ActiveThumbRequests = 0;
	for(auto &pItem : State.m_vpItems)
	{
		if(pItem->m_ThumbState != CAssetCatalogState::EThumbState::DOWNLOADING)
			continue;
		if(!pItem->m_pThumbRequest->Done())
		{
			++ActiveThumbRequests;
			continue;
		}
		pItem->m_ThumbState = pItem->m_pThumbRequest->State() == EHttpState::DONE ? CAssetCatalogState::EThumbState::READY : CAssetCatalogState::EThumbState::FAILED;
		pItem->m_pThumbRequest.reset();
	}

	// ================= layout =================
	CUIRect TopBar, BottomBar, List;
	MainView.HSplitTop(ms_ButtonHeight, &TopBar, &MainView);
	MainView.HSplitTop(8.0f, nullptr, &MainView);
	MainView.HSplitBottom(ms_ButtonHeight, &List, &BottomBar);
	List.HSplitBottom(8.0f, &List, nullptr);

	// top bar: categories | search | refresh
	{
		CUIRect Categories, Search, Refresh;
		TopBar.VSplitRight(25.0f, &TopBar, &Refresh);
		TopBar.VSplitRight(5.0f, &TopBar, nullptr);
		TopBar.VSplitRight(220.0f, &TopBar, &Search);
		TopBar.VSplitRight(10.0f, &Categories, nullptr);

		const float CategoryWidth = Categories.w / (float)NUM_CATALOG_CATEGORIES;
		for(int i = 0; i < NUM_CATALOG_CATEGORIES; ++i)
		{
			CUIRect Button;
			Categories.VSplitLeft(CategoryWidth, &Button, &Categories);
			const int Corners = i == 0 ? IGraphics::CORNER_L : (i == NUM_CATALOG_CATEGORIES - 1 ? IGraphics::CORNER_R : IGraphics::CORNER_NONE);
			const char *pLabel = CatalogText(gs_aCatalogCategories[i].m_pNameRu, gs_aCatalogCategories[i].m_pNameEn);
			if(DoButton_MenuTab(&State.m_aCategoryButtons[i], pLabel, State.m_Category == i, &Button, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
				State.m_Category = i;
		}

		if(Ui()->DoEditBox_Search(&State.m_SearchInput, &Search, 14.0f, !Ui()->IsPopupOpen() && !GameClient()->m_GameConsole.IsActive()))
		{
			State.m_SearchDirty = true;
			State.m_LastSearchEdit = Now;
		}

		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
		const bool RefreshClicked = DoButton_Menu(&State.m_RefreshButton, FontIcon::ARROW_ROTATE_RIGHT, 0, &Refresh);
		TextRender()->SetRenderFlags(0);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		GameClient()->m_Tooltips.DoToolTip(&State.m_RefreshButton, &Refresh, CatalogText("Обновить список", "Refresh the list"));
		if(RefreshClicked)
		{
			State.m_SearchDirty = false;
			StartQuery(false);
		}
	}

	// bottom bar: status | attribution | folder
	{
		CUIRect Status, Attribution, Folder;
		BottomBar.VSplitRight(175.0f, &BottomBar, &Folder);
		BottomBar.VSplitRight(10.0f, &BottomBar, nullptr);
		BottomBar.VSplitLeft(BottomBar.w * 0.45f, &Status, &Attribution);

		char aStatus[128];
		if(State.m_ListState == CAssetCatalogState::EListState::LOADING && State.m_vpItems.empty())
			str_copy(aStatus, CatalogText("Загрузка…", "Loading…"));
		else
			str_format(aStatus, sizeof(aStatus), CatalogText("Показано %d из %d", "Showing %d of %d"), (int)State.m_vpItems.size(), State.m_TotalCount);
		SLabelProperties Props;
		Props.m_MaxWidth = Status.w;
		Props.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&Status, aStatus, 12.0f, TEXTALIGN_ML, Props);

		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.55f);
		Props.m_MaxWidth = Attribution.w;
		Ui()->DoLabel(&Attribution, CatalogText("Ассеты: teedata.net (CC BY 4.0)", "Assets from teedata.net (CC BY 4.0)"), 11.0f, TEXTALIGN_MR, Props);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		if(DoButton_Menu(&State.m_FolderButton, Localize("Assets directory"), 0, &Folder))
		{
			char aDir[IO_MAX_PATH_LENGTH];
			char aBuf[IO_MAX_PATH_LENGTH];
			str_format(aDir, sizeof(aDir), "assets/%s", gs_aCatalogCategories[State.m_Category].m_pAssetFolder);
			Storage()->CreateFolder("assets", IStorage::TYPE_SAVE);
			Storage()->CreateFolder(aDir, IStorage::TYPE_SAVE);
			Storage()->GetCompletePath(IStorage::TYPE_SAVE, aDir, aBuf, sizeof(aBuf));
			Client()->ViewFile(aBuf);
		}
	}

	// ---- empty / error states ----
	if(State.m_vpItems.empty())
	{
		const bool Redesign = CUi::MenuRedesign();
		List.Draw(Redesign ? ColorRGBA(1.0f, 1.0f, 1.0f, 0.05f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, Redesign ? 10.0f : 5.0f);
		CUIRect Label, Button;
		List.HSplitMid(&Label, &Button);
		Label.HSplitBottom(30.0f, nullptr, &Label);
		if(State.m_ListState == CAssetCatalogState::EListState::LOADING)
		{
			Ui()->DoLabel(&Label, CatalogText("Загрузка…", "Loading…"), 16.0f, TEXTALIGN_MC);
		}
		else if(State.m_ListState == CAssetCatalogState::EListState::ERROR)
		{
			TextRender()->TextColor(1.0f, 0.45f, 0.45f, 1.0f);
			Ui()->DoLabel(&Label, CatalogText("Ошибка сети — не удалось связаться с teedata.net", "Network error — could not reach teedata.net"), 16.0f, TEXTALIGN_MC);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
			Button.HSplitTop(10.0f, nullptr, &Button);
			Button.HSplitTop(ms_ButtonHeight, &Button, nullptr);
			Button.VMargin(std::max(0.0f, (Button.w - 160.0f) / 2.0f), &Button);
			if(DoButton_Menu(&State.m_RetryButton, CatalogText("Повторить", "Retry"), 0, &Button))
				StartQuery(false);
		}
		else
		{
			Ui()->DoLabel(&Label, CatalogText("Ничего не найдено", "Nothing found"), 16.0f, TEXTALIGN_MC);
		}
		return;
	}

	// ---- card grid ----
	const bool Redesign = CUi::MenuRedesign();
	const float Spacing = 8.0f;
	const float MinCardWidth = 150.0f;
	const float ThumbHeight = State.m_ActiveCategory == CATALOG_CATEGORY_GAME ? 80.0f : 110.0f;
	const float CardHeight = 6.0f + ThumbHeight + 4.0f + 14.0f + 12.0f + 4.0f + 20.0f + 6.0f;

	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = CardHeight + Spacing;
	State.m_ScrollRegion.Begin(&List, &ScrollParams);
	CUIRect Content = List;

	const int Columns = std::max(1, (int)((Content.w + Spacing) / (MinCardWidth + Spacing)));
	const float CardWidth = (Content.w - Spacing * (Columns - 1)) / Columns;
	const char *pActiveConfig = CatalogActiveConfig(State.m_ActiveCategory);

	int ThumbLoadsThisFrame = 0;
	const int NumItems = (int)State.m_vpItems.size();
	CUIRect Row;
	for(int Index = 0; Index < NumItems; ++Index)
	{
		const int Column = Index % Columns;
		if(Column == 0)
		{
			if(Index > 0)
				Content.HSplitTop(Spacing, nullptr, &Content);
			Content.HSplitTop(CardHeight, &Row, &Content);
		}
		CUIRect Card = {Row.x + Column * (CardWidth + Spacing), Row.y, CardWidth, CardHeight};
		if(!State.m_ScrollRegion.AddRect(Card))
			continue;

		CAssetCatalogState::SItem &Item = *State.m_vpItems[Index];
		const bool Active = Item.m_Installed && pActiveConfig != nullptr && str_comp(pActiveConfig, Item.m_aFileName) == 0;

		ColorRGBA CardColor = Redesign ? ColorRGBA(1.0f, 1.0f, 1.0f, 0.05f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f);
		if(Active)
			CardColor = Redesign ? ColorRGBA(0.45f, 1.0f, 0.55f, 0.10f) : ColorRGBA(0.2f, 0.6f, 0.25f, 0.30f);
		Card.Draw(CardColor, IGraphics::CORNER_ALL, Redesign ? 10.0f : 5.0f);
		Card.Margin(6.0f, &Card);

		CUIRect Thumb, Name, Author, Button;
		Card.HSplitTop(ThumbHeight, &Thumb, &Card);
		Card.HSplitTop(4.0f, nullptr, &Card);
		Card.HSplitTop(14.0f, &Name, &Card);
		Card.HSplitTop(12.0f, &Author, &Card);
		Card.HSplitBottom(20.0f, nullptr, &Button);

		// thumbnail: disk cache first, then teedata.net
		if(Item.m_ThumbState == CAssetCatalogState::EThumbState::NONE)
		{
			char aCachePath[IO_MAX_PATH_LENGTH];
			str_format(aCachePath, sizeof(aCachePath), "%s/%s/%d.png", CATALOG_CACHE_DIR, gs_aCatalogCategories[State.m_ActiveCategory].m_pApiType, Item.m_Id);
			if(Storage()->FileExists(aCachePath, IStorage::TYPE_SAVE))
			{
				Item.m_ThumbState = CAssetCatalogState::EThumbState::READY;
			}
			else if(ActiveThumbRequests < CATALOG_MAX_THUMB_REQUESTS)
			{
				char aUrl[256];
				str_format(aUrl, sizeof(aUrl), "%s%s", CATALOG_FILES_URL, Item.m_aThumbPath);
				Item.m_pThumbRequest = HttpGetFile(aUrl, Storage(), aCachePath, IStorage::TYPE_SAVE);
				Item.m_pThumbRequest->Timeout(CTimeout{8000, 30000, 100, 10});
				Item.m_pThumbRequest->MaxResponseSize(4 * 1024 * 1024);
				Item.m_pThumbRequest->SkipByFileTime(false);
				Item.m_pThumbRequest->LogProgress(HTTPLOG::FAILURE);
				Http()->Run(Item.m_pThumbRequest);
				Item.m_ThumbState = CAssetCatalogState::EThumbState::DOWNLOADING;
				++ActiveThumbRequests;
			}
		}
		if(Item.m_ThumbState == CAssetCatalogState::EThumbState::READY && ThumbLoadsThisFrame < CATALOG_MAX_THUMB_LOADS_PER_FRAME)
		{
			++ThumbLoadsThisFrame;
			char aCachePath[IO_MAX_PATH_LENGTH];
			str_format(aCachePath, sizeof(aCachePath), "%s/%s/%d.png", CATALOG_CACHE_DIR, gs_aCatalogCategories[State.m_ActiveCategory].m_pApiType, Item.m_Id);
			Item.m_ThumbTexture = Graphics()->LoadTexture(aCachePath, IStorage::TYPE_SAVE);
			if(Item.m_ThumbTexture.IsValid() && !Item.m_ThumbTexture.IsNullTexture())
			{
				Item.m_ThumbState = CAssetCatalogState::EThumbState::LOADED;
			}
			else
			{
				Item.m_ThumbState = CAssetCatalogState::EThumbState::FAILED;
				Storage()->RemoveFile(aCachePath, IStorage::TYPE_SAVE);
			}
		}

		if(Item.m_ThumbState == CAssetCatalogState::EThumbState::LOADED)
		{
			const float Aspect = (Item.m_Width > 0 && Item.m_Height > 0) ? (float)Item.m_Width / (float)Item.m_Height : 1.0f;
			float DrawW = Thumb.w;
			float DrawH = DrawW / Aspect;
			if(DrawH > Thumb.h)
			{
				DrawH = Thumb.h;
				DrawW = DrawH * Aspect;
			}
			Graphics()->WrapClamp();
			Graphics()->TextureSet(Item.m_ThumbTexture);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
			IGraphics::CQuadItem QuadItem(Thumb.x + (Thumb.w - DrawW) / 2.0f, Thumb.y + (Thumb.h - DrawH) / 2.0f, DrawW, DrawH);
			Graphics()->QuadsDrawTL(&QuadItem, 1);
			Graphics()->QuadsEnd();
			Graphics()->WrapNormal();
		}
		else
		{
			Thumb.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.15f), IGraphics::CORNER_ALL, Redesign ? 6.0f : 3.0f);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.4f);
			Ui()->DoLabel(&Thumb, Item.m_ThumbState == CAssetCatalogState::EThumbState::FAILED ? CatalogText("Нет превью", "No preview") : CatalogText("Загрузка…", "Loading…"), 10.0f, TEXTALIGN_MC);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
		}

		// installed badge
		if(Item.m_Installed)
		{
			CUIRect Badge;
			Thumb.VSplitRight(18.0f, nullptr, &Badge);
			Badge.HSplitTop(18.0f, &Badge, nullptr);
			Badge.Draw(ColorRGBA(0.25f, 0.75f, 0.35f, 0.85f), IGraphics::CORNER_ALL, 9.0f);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Ui()->DoLabel(&Badge, FontIcon::CHECK, 10.0f, TEXTALIGN_MC);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		}

		SLabelProperties Props;
		Props.m_MaxWidth = Name.w;
		Props.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&Name, Item.m_aName, 12.0f, TEXTALIGN_MC, Props);
		if(Item.m_aAuthor[0] != '\0')
		{
			char aAuthor[96];
			str_format(aAuthor, sizeof(aAuthor), CatalogText("автор: %s", "by %s"), Item.m_aAuthor);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.55f);
			Props.m_MaxWidth = Author.w;
			Ui()->DoLabel(&Author, aAuthor, 10.0f, TEXTALIGN_MC, Props);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
		}

		// action button
		const CAssetCatalogState::SDownload *pDownload = State.FindDownload(State.m_ActiveCategory, Item.m_aFileName);
		if(pDownload != nullptr)
		{
			char aLabel[64];
			const int Progress = pDownload->m_pRequest->Progress();
			if(Progress > 0)
				str_format(aLabel, sizeof(aLabel), "%s %d%%", CatalogText("Загрузка", "Downloading"), Progress);
			else
				str_copy(aLabel, CatalogText("Загрузка…", "Downloading…"));
			DoButton_Menu(&Item.m_ActionButton, aLabel, 1, &Button);
		}
		else if(Active)
		{
			DoButton_Menu(&Item.m_ActionButton, CatalogText("Используется", "In use"), 1, &Button);
		}
		else if(Item.m_Installed)
		{
			if(DoButton_Menu(&Item.m_ActionButton, CatalogText("Использовать", "Use"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.45f, 1.0f, 0.55f, 0.5f)))
			{
				const int Category = State.m_ActiveCategory;
				if(Category == CATALOG_CATEGORY_GAME)
				{
					str_copy(g_Config.m_ClAssetGame, Item.m_aFileName);
					GameClient()->LoadGameSkin(g_Config.m_ClAssetGame);
				}
				else if(Category == CATALOG_CATEGORY_EMOTICONS)
				{
					str_copy(g_Config.m_ClAssetEmoticons, Item.m_aFileName);
					GameClient()->LoadEmoticonsSkin(g_Config.m_ClAssetEmoticons);
				}
				else if(Category == CATALOG_CATEGORY_PARTICLES)
				{
					str_copy(g_Config.m_ClAssetParticles, Item.m_aFileName);
					GameClient()->LoadParticlesSkin(g_Config.m_ClAssetParticles);
				}
				else if(Category == CATALOG_CATEGORY_ENTITIES)
				{
					str_copy(g_Config.m_ClAssetsEntities, Item.m_aFileName);
					GameClient()->m_MapImages.ChangeEntitiesPath(g_Config.m_ClAssetsEntities);
				}
			}
		}
		else
		{
			const char *pLabel = Item.m_Failed ? CatalogText("Ошибка — повторить", "Failed — retry") : CatalogText("Скачать", "Download");
			if(DoButton_Menu(&Item.m_ActionButton, pLabel, 0, &Button))
			{
				char aUrl[256];
				char aDest[IO_MAX_PATH_LENGTH];
				str_format(aUrl, sizeof(aUrl), "%s%s", CATALOG_FILES_URL, Item.m_aFilePath);
				CatalogAssetPath(State.m_ActiveCategory, Item.m_aFileName, aDest, sizeof(aDest));

				CAssetCatalogState::SDownload Download;
				Download.m_Category = State.m_ActiveCategory;
				str_copy(Download.m_aFileName, Item.m_aFileName);
				Download.m_pRequest = HttpGet(aUrl);
				Download.m_pRequest->WriteToFileAndMemory(Storage(), aDest, IStorage::TYPE_SAVE);
				Download.m_pRequest->ValidateBeforeOverwrite(true);
				Download.m_pRequest->SkipByFileTime(false);
				Download.m_pRequest->Timeout(CTimeout{8000, 0, 100, 15});
				Download.m_pRequest->MaxResponseSize(32 * 1024 * 1024);
				Download.m_pRequest->LogProgress(HTTPLOG::FAILURE);
				Item.m_Failed = false;
				Http()->Run(Download.m_pRequest);
				State.m_vDownloads.push_back(std::move(Download));
			}
		}
		GameClient()->m_Tooltips.DoToolTip(&Item.m_ActionButton, &Button, Item.m_Installed ? CatalogText("Установлено в assets/", "Installed in assets/") : CatalogText("Скачать в assets/ (teedata.net)", "Download to assets/ (teedata.net)"));
	}

	// load more
	const bool HasMore = (int)State.m_vpItems.size() < State.m_TotalCount && State.m_LoadedPage > 0;
	if(HasMore || State.m_ListState != CAssetCatalogState::EListState::IDLE)
	{
		CUIRect More;
		Content.HSplitTop(Spacing, nullptr, &Content);
		Content.HSplitTop(ms_ButtonHeight, &More, &Content);
		More.VMargin(std::max(0.0f, (More.w - 220.0f) / 2.0f), &More);
		if(State.m_ScrollRegion.AddRect(More))
		{
			if(State.m_ListState == CAssetCatalogState::EListState::LOADING)
			{
				Ui()->DoLabel(&More, CatalogText("Загрузка…", "Loading…"), 13.0f, TEXTALIGN_MC);
			}
			else if(State.m_ListState == CAssetCatalogState::EListState::ERROR)
			{
				if(DoButton_Menu(&State.m_RetryButton, CatalogText("Ошибка сети — повторить", "Network error — retry"), 0, &More))
					StartQuery(true);
			}
			else if(DoButton_Menu(&State.m_LoadMoreButton, CatalogText("Загрузить ещё", "Load more"), 0, &More))
			{
				StartQuery(true);
			}
		}
	}

	State.m_ScrollRegion.End();
}
