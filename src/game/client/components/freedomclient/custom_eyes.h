#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_CUSTOM_EYES_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_CUSTOM_EYES_H

#include <base/color.h>
#include <base/vmath.h>

#include <engine/graphics.h>

#include <game/client/component.h>
#include <game/client/render.h>

#include <string>
#include <vector>

class CJsonWriter;
typedef struct _json_value json_value;

// Freedom: eyes you draw yourself (the eyes editor in the skin settings). They are shapes (brush and
// eraser strokes, straight lines, dots) baked into one eye texture per emote. The tee renderer uses
// them instead of the eyes of the skin, on your own tee only: nobody else sees them. Designs can be
// kept as presets (the eyes presets next to the editor).
class CCustomEyes : public CComponent
{
public:
	// the emotes with their own eyes, the same values as EMOTE_NORMAL..EMOTE_BLINK. An emote without
	// own shapes uses the normal ones; blink (also when frozen) then squashes them like the game does
	enum
	{
		SLOT_NORMAL = 0,
		SLOT_PAIN,
		SLOT_HAPPY,
		SLOT_SURPRISE,
		SLOT_ANGRY,
		SLOT_BLINK,
		NUM_SLOTS,
	};

	enum EShapeType
	{
		SHAPE_STROKE = 0, // freehand path (brush or eraser)
		SHAPE_LINE, // straight line: 2 points
		SHAPE_DOT, // filled ellipse: the center and the radii
		NUM_SHAPE_TYPES,
	};

	// coordinates in the eye texture, 0..1 from the top left: the left eye, the right one is its mirror
	struct SShape
	{
		int m_Type = SHAPE_STROKE;
		bool m_Erase = false;
		ColorRGBA m_Color = ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f);
		float m_Size = 0.1f; // thickness of a stroke or a line
		vec2 m_Radius = vec2(0.05f, 0.05f); // dot
		std::vector<vec2> m_vPoints;
	};

	// a whole set of eyes: the shapes of every emote
	struct SDesign
	{
		std::vector<SShape> m_avShapes[NUM_SLOTS];
		bool m_OverSkin = false;
	};

	static constexpr int PRESET_CODE_LENGTH = 8;

	struct SPreset
	{
		std::string m_Name;
		char m_aCode[PRESET_CODE_LENGTH + 1] = ""; // unique: 8 random letters (upper and lower case) and digits
		SDesign m_Design;
		// a small texture of the normal eyes for the preview, made when it is first shown
		IGraphics::CTextureHandle m_PreviewTexture;
		SCustomEyesRender m_PreviewRender;
		bool m_PreviewReady = false;
		char m_ListId = 0;
		char m_EditButtonId = 0;
		char m_ExportButtonId = 0;
		char m_DeleteButtonId = 0;
	};

	static constexpr int TEXTURE_SIZE = 256;
	static constexpr int PREVIEW_TEXTURE_SIZE = 128;
	static constexpr int NUM_SKIN_EYES = 6; // CSkin::CSkinTextures::m_aEyes

	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnRender() override;
	void OnShutdown() override;

	std::vector<SShape> &Shapes(int Slot) { return m_Design.m_avShapes[Slot]; }
	const std::vector<SShape> &EffectiveShapes(int Slot) const;
	bool HasOwnShapes(int Slot) const { return !m_Design.m_avShapes[Slot].empty(); }
	// the slot draws something that can be seen (an emote erased to nothing shows the normal eyes)
	bool HasVisibleEyes(int Slot) const { return m_aSlotTextures[Slot].IsValid(); }
	// the shapes of the slot were changed: its texture is rebuilt (RebuildTextures, once per frame)
	void Changed(int Slot);
	void RebuildTextures();
	void Save();

	const SDesign &Design() const { return m_Design; }
	void SetDesign(const SDesign &Design);
	bool OverSkin() const { return m_Design.m_OverSkin; }
	void SetOverSkin(bool OverSkin);

	// presets: kept in a file of their own
	std::vector<SPreset> &Presets() { return m_vPresets; }
	int AddPreset(); // the current eyes as a new preset, returns its index
	int AddRandomPreset(); // new random eyes (all the emotes) as a new preset
	void ApplyPreset(int Index);
	void DeletePreset(int Index);
	int AppliedPreset() const { return m_AppliedPreset; }
	const SCustomEyesRender *PresetRender(int Index);
	int FindPreset(const char *pCode) const;
	// Freedom: a preset shared through the service takes the service's code (when no other preset has it)
	bool SetPresetCode(int Index, const char *pCode);
	static bool IsShareCode(const char *pText); // 8 letters and digits

	// sharing: "FCEYES1:<code>:<base64 of the compressed eyes>", the whole preset in one line of text
	std::string ExportPreset(int Index) const;
	enum EImportResult
	{
		IMPORT_INVALID = 0, // no preset in the text
		IMPORT_ADDED,
		IMPORT_ALREADY_THERE,
	};
	// finds a shared preset anywhere in the text and adds it (unless its code is known already)
	EImportResult ImportPreset(const char *pText, int *pIndex);

	// for CTeeRenderInfo::m_pCustomEyes: your tee or your dummy as set in the options (the eyes are
	// off where they are off), and the editor (always the drawn eyes). Kept up to date every frame.
	const SCustomEyesRender *RenderFor(bool Dummy) const { return &m_aRender[Dummy ? 1 : 0]; }
	const SCustomEyesRender *EditorRender() const { return &m_EditorRender; }
	// the emote slot that a skin eye index uses (the dead eyes are the normal ones)
	static int SlotOfSkinEye(int SkinEye);

private:
	SDesign m_Design;
	std::vector<SPreset> m_vPresets;
	int m_AppliedPreset = -1;
	IGraphics::CTextureHandle m_aSlotTextures[NUM_SLOTS];
	SCustomEyesRender m_aRender[2];
	SCustomEyesRender m_EditorRender;
	bool m_aDirty[NUM_SLOTS] = {};
	bool m_AnyDrawn = false;
	bool m_Unsaved = false;

	void UpdateRender();
	void Load();
	void LoadPresets();
	void SavePresets();
	int AddPresetWith(const SDesign &Design, const std::string &Name, const char *pCode = nullptr);
	std::string NumberedName(const char *pRussianBase, const char *pEnglishBase) const;
	void MakeUniqueCode(char *pCode) const;
	static void RandomDesign(SDesign &Design);
	static void WriteDesign(CJsonWriter &Writer, const SDesign &Design);
	static void ReadDesign(const json_value *pObject, SDesign &Design);
	// false when nothing can be seen (then Image is not allocated)
	static bool Rasterize(const std::vector<SShape> &vShapes, int Size, CImageInfo &Image);
};

#endif
