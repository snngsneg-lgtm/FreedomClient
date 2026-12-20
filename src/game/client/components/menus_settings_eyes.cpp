/* Freedom: the eyes editor in the skin settings: draw your own eyes for your tee (see CCustomEyes) */
#include "menus.h"

#include <base/math.h>
#include <base/str.h>

#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/http.h>
#include <engine/shared/json.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/animstate.h>
#include <game/client/components/freedomclient/custom_eyes.h>
#include <game/client/components/tooltips.h>
#include <game/client/gameclient.h>
#include <game/client/lineinput.h>
#include <game/client/render.h>
#include <game/client/ui.h>
#include <game/client/ui_listbox.h>

#include <algorithm>
#include <cmath>
#include <vector>

using SEyeShape = CCustomEyes::SShape;

namespace
{
enum
{
	EYES_TOOL_BRUSH = 0,
	EYES_TOOL_LINE,
	EYES_TOOL_DOT,
	EYES_TOOL_ERASER,
	EYES_TOOL_MOVE,
	NUM_EYES_TOOLS,
};

enum
{
	EYES_DRAG_NONE = 0,
	EYES_DRAG_STROKE,
	EYES_DRAG_LINE,
	EYES_DRAG_DOT,
	EYES_DRAG_MOVE,
	EYES_DRAG_HANDLE,
};

constexpr float MIN_EYE_SIZE = 0.004f;

const char *EyesText(const char *pRu, const char *pEn)
{
	return str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? pRu : pEn;
}

float SegmentDistance(vec2 P, vec2 A, vec2 B)
{
	const vec2 AB = B - A;
	const float LengthSquared = dot(AB, AB);
	const float T = LengthSquared > 1e-9f ? std::clamp(dot(P - A, AB) / LengthSquared, 0.0f, 1.0f) : 0.0f;
	return length(P - (A + AB * T));
}

void ShapeBounds(const SEyeShape &Shape, vec2 &Min, vec2 &Max)
{
	if(Shape.m_Type == CCustomEyes::SHAPE_DOT)
	{
		Min = Shape.m_vPoints[0] - Shape.m_Radius;
		Max = Shape.m_vPoints[0] + Shape.m_Radius;
		return;
	}
	Min = Max = Shape.m_vPoints[0];
	for(const vec2 &Point : Shape.m_vPoints)
	{
		Min = vec2(std::min(Min.x, Point.x), std::min(Min.y, Point.y));
		Max = vec2(std::max(Max.x, Point.x), std::max(Max.y, Point.y));
	}
	const vec2 Half = vec2(Shape.m_Size, Shape.m_Size) * 0.5f;
	Min -= Half;
	Max += Half;
}

// eraser strokes are invisible, they are not picked
bool HitShape(const SEyeShape &Shape, vec2 Pos, float Tolerance)
{
	if(Shape.m_vPoints.empty() || Shape.m_Erase)
		return false;
	if(Shape.m_Type == CCustomEyes::SHAPE_DOT)
	{
		const vec2 Delta = Pos - Shape.m_vPoints[0];
		const vec2 Reach = Shape.m_Radius + vec2(Tolerance, Tolerance);
		return length(vec2(Delta.x / Reach.x, Delta.y / Reach.y)) <= 1.0f;
	}
	const float Reach = Shape.m_Size * 0.5f + Tolerance;
	if(Shape.m_vPoints.size() == 1)
		return distance(Pos, Shape.m_vPoints[0]) <= Reach;
	for(size_t i = 0; i + 1 < Shape.m_vPoints.size(); ++i)
	{
		if(SegmentDistance(Pos, Shape.m_vPoints[i], Shape.m_vPoints[i + 1]) <= Reach)
			return true;
	}
	return false;
}

// the handles: the two ends of a line; the width, the height and the size of a dot; the size of a stroke
int ShapeHandles(const SEyeShape &Shape, vec2 *pHandles)
{
	if(Shape.m_vPoints.empty())
		return 0;
	if(Shape.m_Type == CCustomEyes::SHAPE_LINE && Shape.m_vPoints.size() == 2)
	{
		pHandles[0] = Shape.m_vPoints[0];
		pHandles[1] = Shape.m_vPoints[1];
		return 2;
	}
	if(Shape.m_Type == CCustomEyes::SHAPE_DOT)
	{
		const vec2 Center = Shape.m_vPoints[0];
		pHandles[0] = Center + vec2(Shape.m_Radius.x, 0.0f);
		pHandles[1] = Center + vec2(0.0f, Shape.m_Radius.y);
		pHandles[2] = Center + Shape.m_Radius;
		return 3;
	}
	vec2 Min, Max;
	ShapeBounds(Shape, Min, Max);
	pHandles[0] = Max;
	return 1;
}

// with Shift a line end snaps to steps of 15 degrees around the other end
vec2 SnapAngle(vec2 From, vec2 To)
{
	const vec2 Delta = To - From;
	const float Length = length(Delta);
	if(Length < 1e-6f)
		return To;
	const float Step = pi / 12.0f;
	const float Angle = std::round(std::atan2(Delta.y, Delta.x) / Step) * Step;
	return From + vec2(std::cos(Angle), std::sin(Angle)) * Length;
}

void DragHandle(SEyeShape &Shape, const SEyeShape &Original, int Handle, vec2 Pos, bool Shift)
{
	if(Original.m_Type == CCustomEyes::SHAPE_LINE)
	{
		Shape.m_vPoints[Handle] = Shift ? SnapAngle(Original.m_vPoints[1 - Handle], Pos) : Pos;
	}
	else if(Original.m_Type == CCustomEyes::SHAPE_DOT)
	{
		const vec2 Center = Original.m_vPoints[0];
		if(Handle == 0)
			Shape.m_Radius.x = std::max(std::fabs(Pos.x - Center.x), MIN_EYE_SIZE);
		else if(Handle == 1)
			Shape.m_Radius.y = std::max(std::fabs(Pos.y - Center.y), MIN_EYE_SIZE);
		else
		{
			// the corner keeps the proportions
			const float From = length(Original.m_Radius);
			const float Scale = From > 1e-6f ? length(Pos - Center) / From : 1.0f;
			Shape.m_Radius = vec2(std::max(Original.m_Radius.x * Scale, MIN_EYE_SIZE), std::max(Original.m_Radius.y * Scale, MIN_EYE_SIZE));
		}
	}
	else
	{
		// a stroke grows around the middle of its bounds, its thickness too
		vec2 Min, Max;
		ShapeBounds(Original, Min, Max);
		const vec2 Center = (Min + Max) * 0.5f;
		const float From = length(Max - Center);
		const float Scale = std::max(From > 1e-6f ? length(Pos - Center) / From : 1.0f, 0.05f);
		for(size_t i = 0; i < Shape.m_vPoints.size() && i < Original.m_vPoints.size(); ++i)
			Shape.m_vPoints[i] = Center + (Original.m_vPoints[i] - Center) * Scale;
		Shape.m_Size = std::max(Original.m_Size * Scale, MIN_EYE_SIZE);
	}
}

void ScaleShape(SEyeShape &Shape, float Factor)
{
	if(Shape.m_Type == CCustomEyes::SHAPE_DOT)
		Shape.m_Radius = vec2(std::clamp(Shape.m_Radius.x * Factor, MIN_EYE_SIZE, 1.0f), std::clamp(Shape.m_Radius.y * Factor, MIN_EYE_SIZE, 1.0f));
	else
		Shape.m_Size = std::clamp(Shape.m_Size * Factor, MIN_EYE_SIZE, 1.0f);
}

// the size slider value (% of the eye) of a shape: the thickness, or the diameter of a dot
int ShapeSizePercent(const SEyeShape &Shape)
{
	const float Size = Shape.m_Type == CCustomEyes::SHAPE_DOT ? std::max(Shape.m_Radius.x, Shape.m_Radius.y) * 2.0f : Shape.m_Size;
	return std::clamp(round_to_int(Size * 100.0f), 1, 100);
}

// the skin eye (CSkin::CSkinTextures::m_aEyes) of an emote slot
int SkinEyeOfSlot(int Slot)
{
	static const int s_aSkinEyes[CCustomEyes::NUM_SLOTS] = {0, 2, 3, 5, 1, 0}; // normal, pain, happy, surprise, angry, blink (squashed normal)
	return s_aSkinEyes[std::clamp(Slot, 0, (int)CCustomEyes::NUM_SLOTS - 1)];
}
} // namespace

void CMenus::EyesEditorPushUndo()
{
	SEyesEditor &Editor = m_EyesEditor;
	Editor.m_vUndo.push_back({Editor.m_Slot, GameClient()->m_CustomEyes.Shapes(Editor.m_Slot)});
	if(Editor.m_vUndo.size() > 100)
		Editor.m_vUndo.erase(Editor.m_vUndo.begin());
	Editor.m_vRedo.clear();
	Editor.m_PropertyEditShape = -1;
}

void CMenus::EyesEditorPushDesignUndo()
{
	SEyesEditor &Editor = m_EyesEditor;
	Editor.m_vUndo.push_back({-1, {}, GameClient()->m_CustomEyes.Design()});
	if(Editor.m_vUndo.size() > 100)
		Editor.m_vUndo.erase(Editor.m_vUndo.begin());
	Editor.m_vRedo.clear();
	Editor.m_PropertyEditShape = -1;
}

std::vector<CCustomEyes::SShape> &CMenus::EyesEditorEditableShapes()
{
	CCustomEyes &Eyes = GameClient()->m_CustomEyes;
	std::vector<SEyeShape> &vShapes = Eyes.Shapes(m_EyesEditor.m_Slot);
	// an emote that still shows the normal eyes gets its own copy of them, that copy is changed
	// (blink starts empty: it shows the normal eyes squashed until something is drawn for it)
	if(m_EyesEditor.m_Slot != CCustomEyes::SLOT_NORMAL && m_EyesEditor.m_Slot != CCustomEyes::SLOT_BLINK && vShapes.empty())
		vShapes = Eyes.Shapes(CCustomEyes::SLOT_NORMAL);
	return vShapes;
}

void CMenus::EyesEditorUndo(bool Redo)
{
	SEyesEditor &Editor = m_EyesEditor;
	std::vector<SEyesEditor::SSnapshot> &vFrom = Redo ? Editor.m_vRedo : Editor.m_vUndo;
	std::vector<SEyesEditor::SSnapshot> &vTo = Redo ? Editor.m_vUndo : Editor.m_vRedo;
	if(vFrom.empty())
		return;
	SEyesEditor::SSnapshot Snapshot = std::move(vFrom.back());
	vFrom.pop_back();
	CCustomEyes &Eyes = GameClient()->m_CustomEyes;
	if(Snapshot.m_Slot < 0)
	{
		// all the eyes at once (a preset was put on)
		vTo.push_back({-1, {}, Eyes.Design()});
		Eyes.SetDesign(Snapshot.m_Design);
		Eyes.Save();
		Editor.m_Selected = -1;
		Editor.m_PropertyEditShape = -1;
		return;
	}
	vTo.push_back({Snapshot.m_Slot, Eyes.Shapes(Snapshot.m_Slot)});
	Eyes.Shapes(Snapshot.m_Slot) = std::move(Snapshot.m_vShapes);
	Eyes.Changed(Snapshot.m_Slot);
	Eyes.Save();
	Editor.m_Slot = Snapshot.m_Slot;
	Editor.m_Selected = -1;
	Editor.m_PropertyEditShape = -1;
}

void CMenus::RenderEyesEditor(CUIRect MainView, const CTeeRenderInfo &OwnSkinInfo)
{
	CCustomEyes &Eyes = GameClient()->m_CustomEyes;
	SEyesEditor &Editor = m_EyesEditor;
	Editor.m_Slot = std::clamp(Editor.m_Slot, 0, (int)CCustomEyes::NUM_SLOTS - 1);
	const int Slot = Editor.m_Slot;
	const bool Shift = Input()->ShiftIsPressed();
	const ColorRGBA DrawColor = color_cast<ColorRGBA>(ColorHSLA(Editor.m_ColorHsla, true));

	// layout: the canvas | the tools | the emotes, the preview and the options
	CUIRect Canvas, Tools, Side;
	const float CanvasSize = std::clamp(std::min(MainView.h, MainView.w * 0.4f), 100.0f, 420.0f);
	MainView.VSplitLeft(CanvasSize, &Canvas, &Tools);
	Canvas.HSplitTop(CanvasSize, &Canvas, nullptr);
	Tools.VSplitLeft(15.0f, nullptr, &Tools);
	Tools.VSplitLeft(std::min(260.0f, Tools.w * 0.55f), &Tools, &Side);
	Side.VSplitLeft(15.0f, nullptr, &Side);

	const auto SyncFromShape = [&](const SEyeShape &Shape) {
		Editor.m_Size = ShapeSizePercent(Shape);
		if(!Shape.m_Erase)
			Editor.m_ColorHsla = color_cast<ColorHSLA>(Shape.m_Color).Pack(true);
	};
	const auto DeleteSelected = [&]() {
		if(Editor.m_Selected < 0)
			return;
		EyesEditorPushUndo();
		std::vector<SEyeShape> &vShapes = EyesEditorEditableShapes();
		if(Editor.m_Selected < (int)vShapes.size())
			vShapes.erase(vShapes.begin() + Editor.m_Selected);
		Editor.m_Selected = -1;
		Eyes.Changed(Slot);
		Eyes.Save();
	};

	// keyboard: undo, redo, delete
	if(CLineInput::GetActiveInput() == nullptr && Editor.m_Drag == EYES_DRAG_NONE)
	{
		if(Input()->ModifierIsPressed() && Input()->KeyPress(KEY_Z))
			EyesEditorUndo(Shift);
		else if(Input()->ModifierIsPressed() && Input()->KeyPress(KEY_Y))
			EyesEditorUndo(true);
		if(Editor.m_Selected >= 0 && Ui()->ConsumeHotkey(CUi::HOTKEY_DELETE))
			DeleteSelected();
	}

	// ---- the canvas: the face of the tee, a bit zoomed out (both eyes and the body around them).
	// The texture is the left eye, the right eye is its mirror. You draw on either eye: on the right
	// side of the face the mouse is mirrored onto the left eye, so the drawing shows up under it ----
	constexpr float CANVAS_ZOOM = 1.6f; // the canvas is this many eye squares wide
	const float EyeSize = CanvasSize / CANVAS_ZOOM;
	const float AxisX = Canvas.x + CanvasSize / 2.0f; // the middle of the face: the mirror line
	const vec2 EyeTopLeft = vec2(AxisX - 0.6875f * EyeSize, Canvas.y + (CanvasSize - EyeSize) / 2.0f);
	const auto Mirror = [&](vec2 Pos) { return vec2(2.0f * AxisX - Pos.x, Pos.y); };
	const auto Fold = [&](vec2 Pos) { return Pos.x > AxisX ? Mirror(Pos) : Pos; };
	const auto ToEye = [&](vec2 Pos) { return (Fold(Pos) - EyeTopLeft) / EyeSize; };
	const auto FromEye = [&](vec2 Pos) { return EyeTopLeft + Pos * EyeSize; };
	const vec2 Mouse = Ui()->MousePos();
	const vec2 MouseEye = ToEye(Mouse);
	const bool Inside = Ui()->MouseHovered(&Canvas);
	constexpr float HANDLE_SIZE = 7.0f;
	const float PickTolerance = 5.0f / EyeSize;

	{
		const std::vector<SEyeShape> &vShapes = Eyes.EffectiveShapes(Slot);
		if(Editor.m_Selected >= (int)vShapes.size())
			Editor.m_Selected = -1;

		vec2 aHandles[4];
		const int NumHandles = Editor.m_Selected >= 0 ? ShapeHandles(vShapes[Editor.m_Selected], aHandles) : 0;
		int HoveredHandle = -1;
		for(int i = 0; i < NumHandles; ++i)
		{
			if(distance(FromEye(aHandles[i]), Fold(Mouse)) <= HANDLE_SIZE)
				HoveredHandle = i;
		}

		const void *pCanvasId = &Editor.m_CanvasId;
		if(Inside)
			Ui()->SetHotItem(pCanvasId);

		if(Ui()->CheckActiveItem(pCanvasId))
		{
			if(Ui()->MouseButton(0))
			{
				std::vector<SEyeShape> &vEdit = Eyes.Shapes(Slot);
				if(Editor.m_Drag != EYES_DRAG_NONE && Editor.m_DragIndex >= 0 && Editor.m_DragIndex < (int)vEdit.size() && distance(MouseEye, Editor.m_LastDragPos) > 1e-5f)
				{
					Editor.m_LastDragPos = MouseEye;
					SEyeShape &Shape = vEdit[Editor.m_DragIndex];
					bool Modified = true;
					switch(Editor.m_Drag)
					{
					case EYES_DRAG_STROKE:
						// a new point once the mouse moved a bit: smooth, and not too many points
						Modified = distance(Shape.m_vPoints.back(), MouseEye) >= 0.004f;
						if(Modified)
							Shape.m_vPoints.push_back(MouseEye);
						break;
					case EYES_DRAG_LINE:
						Shape.m_vPoints[1] = Shift ? SnapAngle(Shape.m_vPoints[0], MouseEye) : MouseEye;
						break;
					case EYES_DRAG_DOT:
					{
						const vec2 Delta = MouseEye - Editor.m_DragStart;
						if(length(Delta) > 0.01f)
						{
							Shape.m_Radius = vec2(std::max(std::fabs(Delta.x), MIN_EYE_SIZE), std::max(std::fabs(Delta.y), MIN_EYE_SIZE));
							if(Shift)
								Shape.m_Radius.x = Shape.m_Radius.y = std::max(Shape.m_Radius.x, Shape.m_Radius.y);
						}
						else
							Shape.m_Radius = Editor.m_DragShape.m_Radius;
						break;
					}
					case EYES_DRAG_MOVE:
					{
						const vec2 Delta = MouseEye - Editor.m_DragStart;
						for(size_t i = 0; i < Shape.m_vPoints.size() && i < Editor.m_DragShape.m_vPoints.size(); ++i)
							Shape.m_vPoints[i] = Editor.m_DragShape.m_vPoints[i] + Delta;
						break;
					}
					case EYES_DRAG_HANDLE:
						DragHandle(Shape, Editor.m_DragShape, Editor.m_DragHandle, MouseEye, Shift);
						break;
					default:
						Modified = false;
						break;
					}
					if(Modified)
						Eyes.Changed(Slot);
				}
			}
			else
			{
				if(Editor.m_Drag != EYES_DRAG_NONE)
					Eyes.Save();
				Editor.m_Drag = EYES_DRAG_NONE;
				Ui()->SetActiveItem(nullptr);
			}
		}
		else if(Ui()->HotItem() == pCanvasId && Ui()->MouseButtonClicked(0))
		{
			Editor.m_DragStart = MouseEye;
			Editor.m_LastDragPos = MouseEye;
			Editor.m_Drag = EYES_DRAG_NONE;
			if(HoveredHandle >= 0)
			{
				// stretch or size the selected shape by its handle
				EyesEditorPushUndo();
				std::vector<SEyeShape> &vEdit = EyesEditorEditableShapes();
				Editor.m_Drag = EYES_DRAG_HANDLE;
				Editor.m_DragHandle = HoveredHandle;
				Editor.m_DragIndex = Editor.m_Selected;
				Editor.m_DragShape = vEdit[Editor.m_Selected];
			}
			else if(Editor.m_Tool == EYES_TOOL_MOVE ||
				((Editor.m_Tool == EYES_TOOL_LINE || Editor.m_Tool == EYES_TOOL_DOT) && Editor.m_Selected >= 0 && HitShape(vShapes[Editor.m_Selected], MouseEye, PickTolerance)))
			{
				// the move tool picks the shape under the mouse; the line and dot tools move their
				// selected shape when it is grabbed
				if(Editor.m_Tool == EYES_TOOL_MOVE)
				{
					Editor.m_Selected = -1;
					for(int i = (int)vShapes.size() - 1; i >= 0; --i)
					{
						if(HitShape(vShapes[i], MouseEye, PickTolerance))
						{
							Editor.m_Selected = i;
							break;
						}
					}
				}
				if(Editor.m_Selected >= 0)
				{
					SyncFromShape(vShapes[Editor.m_Selected]);
					EyesEditorPushUndo();
					std::vector<SEyeShape> &vEdit = EyesEditorEditableShapes();
					Editor.m_Drag = EYES_DRAG_MOVE;
					Editor.m_DragIndex = Editor.m_Selected;
					Editor.m_DragShape = vEdit[Editor.m_Selected];
				}
			}
			else
			{
				EyesEditorPushUndo();
				std::vector<SEyeShape> &vEdit = EyesEditorEditableShapes();
				SEyeShape Shape;
				Shape.m_Color = DrawColor;
				Shape.m_Size = Editor.m_Size / 100.0f;
				if(Editor.m_Tool == EYES_TOOL_LINE)
				{
					Shape.m_Type = CCustomEyes::SHAPE_LINE;
					Shape.m_vPoints = {MouseEye, MouseEye};
					Editor.m_Drag = EYES_DRAG_LINE;
				}
				else if(Editor.m_Tool == EYES_TOOL_DOT)
				{
					Shape.m_Type = CCustomEyes::SHAPE_DOT;
					Shape.m_vPoints = {MouseEye};
					Shape.m_Radius = vec2(Editor.m_Size / 200.0f, Editor.m_Size / 200.0f);
					Editor.m_Drag = EYES_DRAG_DOT;
				}
				else
				{
					Shape.m_Type = CCustomEyes::SHAPE_STROKE;
					Shape.m_Erase = Editor.m_Tool == EYES_TOOL_ERASER;
					Shape.m_vPoints = {MouseEye};
					Editor.m_Drag = EYES_DRAG_STROKE;
				}
				vEdit.push_back(Shape);
				Editor.m_DragIndex = (int)vEdit.size() - 1;
				Editor.m_DragShape = Shape;
				// a new line or dot stays selected: its handles stretch and size it right away
				Editor.m_Selected = Editor.m_Drag == EYES_DRAG_STROKE ? -1 : Editor.m_DragIndex;
				Eyes.Changed(Slot);
			}
			Ui()->SetActiveItem(pCanvasId);
		}

		// the mouse wheel: the size of the selected shape, else the size of the brush
		if(Inside && Editor.m_Drag == EYES_DRAG_NONE)
		{
			float Factor = 0.0f;
			if(Ui()->ConsumeHotkey(CUi::HOTKEY_SCROLL_UP))
				Factor = 1.12f;
			else if(Ui()->ConsumeHotkey(CUi::HOTKEY_SCROLL_DOWN))
				Factor = 1.0f / 1.12f;
			if(Factor > 0.0f)
			{
				if(Editor.m_Selected >= 0)
				{
					if(Editor.m_PropertyEditShape != Editor.m_Selected)
					{
						EyesEditorPushUndo();
						Editor.m_PropertyEditShape = Editor.m_Selected;
					}
					SEyeShape &Shape = EyesEditorEditableShapes()[Editor.m_Selected];
					ScaleShape(Shape, Factor);
					Editor.m_Size = ShapeSizePercent(Shape);
					Eyes.Changed(Slot);
				}
				else
				{
					const int Step = std::max(1, Editor.m_Size / 8);
					Editor.m_Size = std::clamp(Factor > 1.0f ? Editor.m_Size + Step : Editor.m_Size - Step, 1, 100);
				}
			}
		}

		// changes made above are drawn this frame
		Eyes.RebuildTextures();

		// checkerboard: the transparent parts of the eye
		Canvas.Draw(ColorRGBA(0.16f, 0.16f, 0.18f, 1.0f), IGraphics::CORNER_NONE, 0.0f);
		{
			constexpr int Cells = 16;
			const float Cell = CanvasSize / Cells;
			IGraphics::CQuadItem aCells[Cells * Cells / 2];
			int NumCells = 0;
			for(int y = 0; y < Cells; ++y)
			{
				for(int x = y % 2; x < Cells; x += 2)
					aCells[NumCells++] = IGraphics::CQuadItem(Canvas.x + x * Cell, Canvas.y + y * Cell, Cell, Cell);
			}
			Graphics()->TextureClear();
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.05f);
			Graphics()->QuadsDrawTL(aCells, NumCells);
			Graphics()->QuadsEnd();
		}

		Ui()->ClipEnable(&Canvas);
		{
			// the tee, zoomed in so that its left eye covers the eye square exactly and the middle of
			// its face is the mirror line: what you draw is what your tee gets
			CTeeRenderInfo Info = OwnSkinInfo;
			const float BaseSize = EyeSize / 0.4f;
			Info.m_Size = BaseSize;
			Info.m_pCustomEyes = Eyes.EditorRender();
			const CAnimState *pIdle = CAnimState::GetIdle();
			const float AnimScale = BaseSize / 64.0f;
			const float EyeCenterY = EyeTopLeft.y + EyeSize / 2.0f;
			const vec2 TeePos = vec2(AxisX - pIdle->GetBody()->m_X * AnimScale, EyeCenterY + 0.05f * BaseSize - pIdle->GetBody()->m_Y * AnimScale);
			RenderTools()->RenderTee(pIdle, &Info, Slot, vec2(0.0f, 0.0f), TeePos);

			// the skin's own eyes, faint, as a guide to where the eyes usually are
			if(Editor.m_ShowGuide && !Eyes.EffectiveShapes(Slot).empty() && !Eyes.OverSkin())
			{
				const CSkin::CSkinTextures &SkinTextures = OwnSkinInfo.m_CustomColoredSkin ? OwnSkinInfo.m_ColorableRenderSkin : OwnSkinInfo.m_OriginalRenderSkin;
				Graphics()->TextureSet(SkinTextures.m_aEyes[SkinEyeOfSlot(Slot)]);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(OwnSkinInfo.m_ColorBody.WithAlpha(0.3f));
				// the skin blinks with its normal eyes squashed
				const float GuideHeight = Slot == CCustomEyes::SLOT_BLINK ? EyeSize * 0.375f : EyeSize;
				const float GuideY = EyeTopLeft.y + (EyeSize - GuideHeight) / 2.0f;
				const IGraphics::CQuadItem LeftEye(EyeTopLeft.x, GuideY, EyeSize, GuideHeight);
				Graphics()->QuadsDrawTL(&LeftEye, 1);
				Graphics()->QuadsSetSubset(1.0f, 0.0f, 0.0f, 1.0f); // the right eye is mirrored
				const IGraphics::CQuadItem RightEye(2.0f * AxisX - EyeTopLeft.x - EyeSize, GuideY, EyeSize, GuideHeight);
				Graphics()->QuadsDrawTL(&RightEye, 1);
				Graphics()->QuadsEnd();
			}

			// the middle of the face: the mirror line between the eyes
			Graphics()->TextureClear();
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.25f);
			for(float y = Canvas.y; y < Canvas.y + CanvasSize; y += 10.0f)
			{
				const IGraphics::CQuadItem Dash(AxisX - 0.5f, y, 1.0f, std::min(6.0f, Canvas.y + CanvasSize - y));
				Graphics()->QuadsDrawTL(&Dash, 1);
			}
			Graphics()->QuadsEnd();

			// where an eye can be drawn: the squares of the two eyes
			{
				CUIRect EyeArea;
				EyeArea.x = EyeTopLeft.x;
				EyeArea.y = EyeTopLeft.y;
				EyeArea.w = EyeSize;
				EyeArea.h = EyeSize;
				EyeArea.DrawOutline(ColorRGBA(1.0f, 1.0f, 1.0f, 0.12f));
				EyeArea.x = 2.0f * AxisX - EyeTopLeft.x - EyeSize;
				EyeArea.DrawOutline(ColorRGBA(1.0f, 1.0f, 1.0f, 0.12f));
			}

			const auto DrawEllipseOutline = [&](vec2 Center, vec2 Radius, ColorRGBA Color) {
				constexpr int Segments = 40;
				IGraphics::CLineItem aLines[Segments];
				for(int i = 0; i < Segments; ++i)
				{
					const float A0 = i / (float)Segments * 2.0f * pi;
					const float A1 = (i + 1) / (float)Segments * 2.0f * pi;
					aLines[i] = IGraphics::CLineItem(Center.x + std::cos(A0) * Radius.x, Center.y + std::sin(A0) * Radius.y, Center.x + std::cos(A1) * Radius.x, Center.y + std::sin(A1) * Radius.y);
				}
				Graphics()->TextureClear();
				Graphics()->LinesBegin();
				Graphics()->SetColor(Color);
				Graphics()->LinesDraw(aLines, Segments);
				Graphics()->LinesEnd();
			};
			// on both eyes: the shape and its mirror
			const auto DrawBounds = [&](const SEyeShape &Shape, ColorRGBA Color) {
				vec2 Min, Max;
				ShapeBounds(Shape, Min, Max);
				CUIRect Bounds;
				Bounds.x = FromEye(Min).x;
				Bounds.y = FromEye(Min).y;
				Bounds.w = (Max.x - Min.x) * EyeSize;
				Bounds.h = (Max.y - Min.y) * EyeSize;
				Bounds.DrawOutline(Color);
				Bounds.x = 2.0f * AxisX - Bounds.x - Bounds.w;
				Bounds.DrawOutline(Color.WithAlpha(Color.a * 0.6f));
			};

			const std::vector<SEyeShape> &vDrawn = Eyes.EffectiveShapes(Slot);
			// the move tool shows the shape under the mouse
			if(Inside && Editor.m_Tool == EYES_TOOL_MOVE && Editor.m_Drag == EYES_DRAG_NONE && HoveredHandle < 0)
			{
				for(int i = (int)vDrawn.size() - 1; i >= 0; --i)
				{
					if(HitShape(vDrawn[i], MouseEye, PickTolerance))
					{
						if(i != Editor.m_Selected)
							DrawBounds(vDrawn[i], ColorRGBA(1.0f, 1.0f, 1.0f, 0.35f));
						break;
					}
				}
			}
			// the selected shape: its bounds and its handles
			if(Editor.m_Selected >= 0 && Editor.m_Selected < (int)vDrawn.size())
			{
				const SEyeShape &Shape = vDrawn[Editor.m_Selected];
				DrawBounds(Shape, ColorRGBA(1.0f, 1.0f, 1.0f, 0.6f));
				vec2 aCurrentHandles[4];
				const int NumCurrent = ShapeHandles(Shape, aCurrentHandles);
				for(int i = 0; i < NumCurrent; ++i)
				{
					const bool Hot = i == HoveredHandle || (Editor.m_Drag == EYES_DRAG_HANDLE && i == Editor.m_DragHandle);
					// the handles on both eyes: they work on either one
					for(const vec2 Pos : {FromEye(aCurrentHandles[i]), Mirror(FromEye(aCurrentHandles[i]))})
					{
						CUIRect Handle;
						Handle.x = Pos.x - HANDLE_SIZE / 2.0f;
						Handle.y = Pos.y - HANDLE_SIZE / 2.0f;
						Handle.w = HANDLE_SIZE;
						Handle.h = HANDLE_SIZE;
						Handle.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, Hot ? 1.0f : 0.85f), IGraphics::CORNER_ALL, 2.0f);
						Handle.Margin(1.5f, &Handle);
						Handle.Draw(Hot ? ColorRGBA(0.25f, 0.55f, 1.0f, 1.0f) : ColorRGBA(0.1f, 0.1f, 0.12f, 1.0f), IGraphics::CORNER_ALL, 1.0f);
					}
				}
			}
			// the brush: a circle of its size under the mouse, a faint one on the other eye
			if(Inside && Editor.m_Drag == EYES_DRAG_NONE && HoveredHandle < 0 && Editor.m_Tool != EYES_TOOL_MOVE)
			{
				const float Radius = std::max(Editor.m_Size / 200.0f * EyeSize, 1.0f);
				const ColorRGBA Outline = Editor.m_Tool == EYES_TOOL_ERASER ? ColorRGBA(1.0f, 1.0f, 1.0f, 0.8f) : DrawColor.WithAlpha(0.9f);
				DrawEllipseOutline(Mouse, vec2(Radius, Radius), Outline);
				DrawEllipseOutline(Mouse, vec2(Radius + 1.0f, Radius + 1.0f), ColorRGBA(0.0f, 0.0f, 0.0f, 0.45f));
				DrawEllipseOutline(Mirror(Mouse), vec2(Radius, Radius), Outline.WithAlpha(0.3f));
			}
		}
		Ui()->ClipDisable();
		Canvas.DrawOutline(ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f));
	}

	// ---- the tools ----
	{
		CUIRect Label, Row, Button;
		Tools.HSplitTop(18.0f, &Label, &Tools);
		Ui()->DoLabel(&Label, EyesText("Инструмент", "Tool"), 14.0f, TEXTALIGN_ML);

		static CButtonContainer s_aToolButtons[NUM_EYES_TOOLS];
		const char *apToolNames[NUM_EYES_TOOLS] = {
			EyesText("Кисть", "Brush"),
			EyesText("Линия", "Line"),
			EyesText("Точка", "Dot"),
			EyesText("Ластик", "Eraser"),
			EyesText("Двигать", "Move"),
		};
		const char *apToolTips[NUM_EYES_TOOLS] = {
			EyesText("Рисовать от руки", "Draw freehand"),
			EyesText("Прямая линия: потяни за концы, чтобы растянуть или повернуть. Shift: ровно по углам", "Straight line: drag its ends to stretch or turn it. Shift snaps the angle"),
			EyesText("Точка: потяни, чтобы растянуть в овал (Shift: круг). Ручки: ширина, высота и размер", "Dot: drag to stretch it into an oval (Shift: round). Handles: width, height and size"),
			EyesText("Стирает нарисованное (глаза скина не трогает)", "Erases what you drew (not the skin's eyes)"),
			EyesText("Выбрать фигуру и двигать её. Ручки растягивают, колесо меняет размер, Del удаляет", "Pick a shape and move it. Handles stretch it, the wheel sizes it, Del deletes it"),
		};
		const float ToolButtonWidth = Tools.w / 3.0f;
		for(int Tool = 0; Tool < NUM_EYES_TOOLS; ++Tool)
		{
			if(Tool % 3 == 0)
			{
				Tools.HSplitTop(4.0f, nullptr, &Tools);
				Tools.HSplitTop(22.0f, &Row, &Tools);
			}
			Row.VSplitLeft(ToolButtonWidth, &Button, &Row);
			Button.VMargin(2.0f, &Button);
			if(DoButton_Menu(&s_aToolButtons[Tool], apToolNames[Tool], Editor.m_Tool == Tool, &Button))
			{
				Editor.m_Tool = Tool;
				if(Tool == EYES_TOOL_BRUSH || Tool == EYES_TOOL_ERASER)
					Editor.m_Selected = -1;
			}
			GameClient()->m_Tooltips.DoToolTip(&s_aToolButtons[Tool], &Button, apToolTips[Tool]);
		}

		// the size: of the brush, or of the selected shape
		Tools.HSplitTop(8.0f, nullptr, &Tools);
		Tools.HSplitTop(20.0f, &Row, &Tools);
		const int OldSize = Editor.m_Size;
		Ui()->DoScrollbarOption(&Editor.m_Size, &Editor.m_Size, &Row, EyesText("Размер", "Size"), 1, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
		bool SizeChanged = Editor.m_Size != OldSize;

		// the color: the sliders and a palette
		Tools.HSplitTop(8.0f, nullptr, &Tools);
		Tools.HSplitTop(18.0f, &Label, &Tools);
		Ui()->DoLabel(&Label, EyesText("Цвет", "Color"), 14.0f, TEXTALIGN_ML);
		CUIRect ColorRect;
		Tools.HSplitTop(100.0f, &ColorRect, &Tools);
		bool ColorChanged = RenderHslaScrollbars(&ColorRect, &Editor.m_ColorHsla, true, 0.0f);

		static const ColorRGBA s_aPalette[] = {
			ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			ColorRGBA(0.5f, 0.5f, 0.52f, 1.0f),
			ColorRGBA(0.55f, 0.32f, 0.16f, 1.0f),
			ColorRGBA(0.92f, 0.12f, 0.12f, 1.0f),
			ColorRGBA(1.0f, 0.55f, 0.1f, 1.0f),
			ColorRGBA(1.0f, 0.9f, 0.15f, 1.0f),
			ColorRGBA(0.55f, 0.95f, 0.2f, 1.0f),
			ColorRGBA(0.1f, 0.7f, 0.25f, 1.0f),
			ColorRGBA(0.15f, 0.9f, 0.9f, 1.0f),
			ColorRGBA(0.35f, 0.65f, 1.0f, 1.0f),
			ColorRGBA(0.15f, 0.25f, 0.9f, 1.0f),
			ColorRGBA(0.55f, 0.25f, 0.9f, 1.0f),
			ColorRGBA(1.0f, 0.45f, 0.75f, 1.0f),
			ColorRGBA(0.9f, 0.15f, 0.65f, 1.0f),
			ColorRGBA(0.95f, 0.85f, 0.7f, 1.0f),
		};
		static CButtonContainer s_aPaletteButtons[std::size(s_aPalette)];
		constexpr int PaletteColumns = 8;
		const float SwatchWidth = Tools.w / PaletteColumns;
		for(size_t i = 0; i < std::size(s_aPalette); ++i)
		{
			if(i % PaletteColumns == 0)
			{
				Tools.HSplitTop(4.0f, nullptr, &Tools);
				Tools.HSplitTop(16.0f, &Row, &Tools);
			}
			CUIRect Swatch;
			Row.VSplitLeft(SwatchWidth, &Swatch, &Row);
			Swatch.VMargin(1.5f, &Swatch);
			const bool Hot = Ui()->HotItem() == &s_aPaletteButtons[i];
			Swatch.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, Hot ? 0.9f : 0.25f), IGraphics::CORNER_ALL, 3.0f);
			CUIRect Inner;
			Swatch.Margin(1.0f, &Inner);
			Inner.Draw(s_aPalette[i], IGraphics::CORNER_ALL, 2.5f);
			if(Ui()->DoButtonLogic(&s_aPaletteButtons[i], 0, &Swatch, BUTTONFLAG_LEFT))
			{
				Editor.m_ColorHsla = color_cast<ColorHSLA>(s_aPalette[i]).Pack(true);
				ColorChanged = true;
			}
		}

		// the size and the color apply to the selected shape (one undo step for a series of changes)
		if((SizeChanged || ColorChanged) && Editor.m_Selected >= 0 && Editor.m_Selected < (int)Eyes.EffectiveShapes(Slot).size())
		{
			if(Editor.m_PropertyEditShape != Editor.m_Selected)
			{
				EyesEditorPushUndo();
				Editor.m_PropertyEditShape = Editor.m_Selected;
			}
			SEyeShape &Shape = EyesEditorEditableShapes()[Editor.m_Selected];
			if(SizeChanged)
			{
				if(Shape.m_Type == CCustomEyes::SHAPE_DOT)
				{
					const float Biggest = std::max(std::max(Shape.m_Radius.x, Shape.m_Radius.y), 1e-6f);
					Shape.m_Radius *= (Editor.m_Size / 200.0f) / Biggest;
				}
				else
					Shape.m_Size = Editor.m_Size / 100.0f;
			}
			if(ColorChanged && !Shape.m_Erase)
				Shape.m_Color = color_cast<ColorRGBA>(ColorHSLA(Editor.m_ColorHsla, true));
			Eyes.Changed(Slot);
		}

		// undo, redo, delete, clear
		Tools.HSplitTop(10.0f, nullptr, &Tools);
		Tools.HSplitTop(22.0f, &Row, &Tools);
		CUIRect UndoButton, RedoButton;
		Row.VSplitMid(&UndoButton, &RedoButton, 4.0f);
		static CButtonContainer s_UndoButton, s_RedoButton, s_DeleteButton, s_ClearButton;
		if(DoButton_Menu(&s_UndoButton, EyesText("Отменить", "Undo"), 0, &UndoButton))
			EyesEditorUndo(false);
		GameClient()->m_Tooltips.DoToolTip(&s_UndoButton, &UndoButton, "Ctrl+Z");
		if(DoButton_Menu(&s_RedoButton, EyesText("Вернуть", "Redo"), 0, &RedoButton))
			EyesEditorUndo(true);
		GameClient()->m_Tooltips.DoToolTip(&s_RedoButton, &RedoButton, "Ctrl+Y");

		Tools.HSplitTop(4.0f, nullptr, &Tools);
		Tools.HSplitTop(22.0f, &Row, &Tools);
		CUIRect DeleteButton, ClearButton;
		Row.VSplitMid(&DeleteButton, &ClearButton, 4.0f);
		if(DoButton_Menu(&s_DeleteButton, EyesText("Удалить", "Delete"), 0, &DeleteButton))
			DeleteSelected();
		GameClient()->m_Tooltips.DoToolTip(&s_DeleteButton, &DeleteButton, EyesText("Удалить выбранную фигуру (Del)", "Delete the selected shape (Del)"));
		const bool NormalSlot = Slot == CCustomEyes::SLOT_NORMAL;
		if(DoButton_Menu(&s_ClearButton, NormalSlot ? EyesText("Очистить", "Clear") : EyesText("Как обычные", "Like normal"), 0, &ClearButton) && Eyes.HasOwnShapes(Slot))
		{
			EyesEditorPushUndo();
			Eyes.Shapes(Slot).clear();
			Editor.m_Selected = -1;
			Eyes.Changed(Slot);
			Eyes.Save();
		}
		GameClient()->m_Tooltips.DoToolTip(&s_ClearButton, &ClearButton,
			NormalSlot ? EyesText("Стереть всё: снова будут глаза скина", "Erase everything: the skin's eyes come back") :
			Slot == CCustomEyes::SLOT_BLINK ? EyesText("Моргание снова будет сжатыми обычными глазами", "Blink shows the normal eyes squashed again") :
							  EyesText("У этого выражения будут твои обычные глаза", "This emote shows your normal eyes again"));
	}

	// ---- the emotes, the preview, the options ----
	{
		CUIRect Label, Row, Button, DoneButton, Options, Hints;
		Side.HSplitBottom(22.0f, &Side, &DoneButton);
		Side.HSplitBottom(8.0f, &Side, nullptr);
		Side.HSplitBottom(13.0f, &Side, &Hints);
		Side.HSplitBottom(6.0f, &Side, nullptr);
		Side.HSplitBottom(5 * 20.0f, &Side, &Options);
		Side.HSplitBottom(8.0f, &Side, nullptr);

		Side.HSplitTop(18.0f, &Label, &Side);
		Ui()->DoLabel(&Label, EyesText("Выражение", "Emote"), 14.0f, TEXTALIGN_ML);

		const char *apEmoteNames[CCustomEyes::NUM_SLOTS] = {
			EyesText("Обычные", "Normal"),
			EyesText("Боль", "Pain"),
			EyesText("Радость", "Happy"),
			EyesText("Удивление", "Surprise"),
			EyesText("Злость", "Angry"),
			EyesText("Моргание (и заморозка)", "Blink (and frozen)"),
		};
		const float EmoteButtonSize = std::clamp((Side.w - (CCustomEyes::NUM_SLOTS - 1) * 5.0f) / CCustomEyes::NUM_SLOTS, 20.0f, 40.0f);
		// what an emote without own (visible) eyes shows
		const auto LikeNormalText = [&](int EmoteSlot, bool Short) {
			if(EmoteSlot == CCustomEyes::SLOT_BLINK)
				return Short ? EyesText(" (сжатые обычные)", " (squashed normal)") : EyesText(": пока сжатые обычные", ": squashed normal ones for now");
			return Short ? EyesText(" (как обычные)", " (same as normal)") : EyesText(": пока как обычные", ": same as normal for now");
		};
		Side.HSplitTop(4.0f, nullptr, &Side);
		Side.HSplitTop(EmoteButtonSize, &Row, &Side);
		CTeeRenderInfo EmoteInfo = OwnSkinInfo;
		EmoteInfo.m_Size = EmoteButtonSize;
		EmoteInfo.m_pCustomEyes = Eyes.EditorRender();
		vec2 OffsetToMid;
		CRenderTools::GetRenderTeeOffsetToRenderedTee(CAnimState::GetIdle(), &EmoteInfo, OffsetToMid);
		static CButtonContainer s_aEmoteButtons[CCustomEyes::NUM_SLOTS];
		for(int i = 0; i < CCustomEyes::NUM_SLOTS; ++i)
		{
			Row.VSplitLeft(EmoteButtonSize, &Button, &Row);
			Row.VSplitLeft(5.0f, nullptr, &Row);
			const ColorRGBA ButtonColor = ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f + (Slot == i ? 0.25f : 0.0f));
			if(DoButton_Menu(&s_aEmoteButtons[i], "", Slot == i, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ButtonColor) && Editor.m_Drag == EYES_DRAG_NONE)
			{
				Editor.m_Slot = i;
				Editor.m_Selected = -1;
				Editor.m_PropertyEditShape = -1;
			}
			char aTooltip[128];
			str_format(aTooltip, sizeof(aTooltip), "%s%s", apEmoteNames[i], i != CCustomEyes::SLOT_NORMAL && (!Eyes.HasOwnShapes(i) || !Eyes.HasVisibleEyes(i)) ? LikeNormalText(i, true) : "");
			GameClient()->m_Tooltips.DoToolTip(&s_aEmoteButtons[i], &Button, aTooltip);
			RenderTools()->RenderTee(CAnimState::GetIdle(), &EmoteInfo, i, vec2(1.0f, 0.0f), vec2(Button.x + Button.w / 2.0f, Button.y + Button.h / 2.0f + OffsetToMid.y));
		}

		Side.HSplitTop(4.0f, nullptr, &Side);
		Side.HSplitTop(14.0f, &Label, &Side);
		char aEmoteLabel[128];
		const bool LikeNormal = Slot != CCustomEyes::SLOT_NORMAL && (!Eyes.HasOwnShapes(Slot) || !Eyes.HasVisibleEyes(Slot));
		str_format(aEmoteLabel, sizeof(aEmoteLabel), "%s%s", apEmoteNames[Slot], LikeNormal ? LikeNormalText(Slot, false) : "");
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.7f);
		Ui()->DoLabel(&Label, aEmoteLabel, 11.0f, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		// the preview: your tee with these eyes, looking at the mouse
		Side.HSplitTop(6.0f, nullptr, &Side);
		CUIRect PreviewBox = Side;
		if(PreviewBox.h > 30.0f)
		{
			PreviewBox.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.15f), IGraphics::CORNER_ALL, 6.0f);
			CTeeRenderInfo PreviewInfo = OwnSkinInfo;
			PreviewInfo.m_Size = std::min(PreviewBox.h * 0.75f, PreviewBox.w * 0.6f);
			PreviewInfo.m_pCustomEyes = Eyes.EditorRender();
			vec2 PreviewOffset;
			CRenderTools::GetRenderTeeOffsetToRenderedTee(CAnimState::GetIdle(), &PreviewInfo, PreviewOffset);
			const vec2 TeePos = vec2(PreviewBox.x + PreviewBox.w / 2.0f, PreviewBox.y + PreviewBox.h / 2.0f + PreviewOffset.y);
			const vec2 Delta = Ui()->MousePos() - TeePos;
			const vec2 Direction = length(Delta) > 1.0f ? normalize(Delta) : vec2(1.0f, 0.0f);
			RenderTools()->RenderTee(CAnimState::GetIdle(), &PreviewInfo, Slot, Direction, TeePos);
		}

		// the options
		Options.HSplitTop(20.0f, &Button, &Options);
		if(DoButton_CheckBox(&g_Config.m_FcCustomEyes, EyesText("Мои глаза в игре", "My eyes in the game"), g_Config.m_FcCustomEyes, &Button))
			g_Config.m_FcCustomEyes ^= 1;
		GameClient()->m_Tooltips.DoToolTip(&g_Config.m_FcCustomEyes, &Button, EyesText("Видишь эти глаза только ты, у других твой обычный скин", "Only you see these eyes, the others see your usual skin"));
		Options.HSplitTop(20.0f, &Button, &Options);
		if(DoButton_CheckBox(&g_Config.m_FcCustomEyesStatic, EyesText("Статичные глаза", "Static eyes"), g_Config.m_FcCustomEyesStatic, &Button))
			g_Config.m_FcCustomEyesStatic ^= 1;
		GameClient()->m_Tooltips.DoToolTip(&g_Config.m_FcCustomEyesStatic, &Button, EyesText("Глаза твоего ти стоят посередине лица и не смотрят туда, куда целишься", "The eyes of your tee stay in the middle of its face and don't look where you aim"));
		Options.HSplitTop(20.0f, &Button, &Options);
		if(DoButton_CheckBox(&g_Config.m_FcCustomEyesDummy, EyesText("И у дамми", "On the dummy too"), g_Config.m_FcCustomEyesDummy, &Button))
			g_Config.m_FcCustomEyesDummy ^= 1;
		Options.HSplitTop(20.0f, &Button, &Options);
		static char s_OverSkinCheckbox;
		if(DoButton_CheckBox(&s_OverSkinCheckbox, EyesText("Поверх глаз скина", "Over the skin's eyes"), Eyes.OverSkin(), &Button))
		{
			Eyes.SetOverSkin(!Eyes.OverSkin());
			Eyes.Save();
		}
		GameClient()->m_Tooltips.DoToolTip(&s_OverSkinCheckbox, &Button, EyesText("Глаза скина остаются, твой рисунок ложится поверх них", "The skin's eyes stay, your drawing goes on top of them"));
		Options.HSplitTop(20.0f, &Button, &Options);
		if(DoButton_CheckBox(&Editor.m_ShowGuide, EyesText("Подсказка: глаза скина", "Guide: the skin's eyes"), Editor.m_ShowGuide, &Button))
			Editor.m_ShowGuide = !Editor.m_ShowGuide;
		GameClient()->m_Tooltips.DoToolTip(&Editor.m_ShowGuide, &Button, EyesText("Бледные глаза скина на холсте: видно, где глаза обычно", "The skin's eyes, faint, on the canvas: where the eyes usually are"));

		// the hint
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.5f);
		Ui()->DoLabel(&Hints, EyesText("Рисуй на любом глазу, второй отразится сам", "Draw on either eye, the other one mirrors it"), 10.0f, TEXTALIGN_ML, {.m_MaxWidth = Hints.w});
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		// save to the presets | done
		CUIRect SaveToPresetsButton;
		DoneButton.VSplitMid(&SaveToPresetsButton, &DoneButton, 6.0f);
		static CButtonContainer s_SaveToPresetsButton;
		const bool JustSaved = Client()->GlobalTime() - Editor.m_SavedToPresetsTime < 1.5f;
		if(DoButton_Menu(&s_SaveToPresetsButton, JustSaved ? EyesText("Сохранено", "Saved") : EyesText("В пресеты", "To presets"), JustSaved, &SaveToPresetsButton))
		{
			Eyes.AddPreset();
			Editor.m_SavedToPresetsTime = Client()->GlobalTime();
		}
		GameClient()->m_Tooltips.DoToolTip(&s_SaveToPresetsButton, &SaveToPresetsButton, EyesText("Сохранить эти глаза в пресеты (кнопка «Пресеты глаз» рядом с редактором)", "Save these eyes to the presets (the eyes presets button next to the editor)"));

		static CButtonContainer s_DoneButton;
		if(DoButton_Menu(&s_DoneButton, EyesText("Готово", "Done"), 0, &DoneButton))
		{
			Editor.m_Open = false;
			Editor.m_Selected = -1;
			Eyes.Save();
		}
	}
}

void CMenus::RenderEyesPresets(CUIRect MainView, const CTeeRenderInfo &OwnSkinInfo)
{
	CCustomEyes &Eyes = GameClient()->m_CustomEyes;
	SEyesEditor &Editor = m_EyesEditor;
	const float Now = Client()->GlobalTime();
	if(Editor.m_DeleteArmed >= 0 && Now - Editor.m_DeleteArmedTime > 3.0f)
		Editor.m_DeleteArmed = -1;

	const auto SetStatus = [&](bool Error, const char *pMessage) {
		str_copy(Editor.m_aPresetsStatus, pMessage, sizeof(Editor.m_aPresetsStatus));
		Editor.m_PresetsStatusTime = Now;
		Editor.m_PresetsStatusError = Error;
	};
	// Freedom: requests of the 8 character codes (Freedom Client service)
	static std::shared_ptr<IHttpRequest> s_pShareRequest;
	static std::shared_ptr<IHttpRequest> s_pFetchRequest;
	static std::string s_ShareCode; // the preset's code when the upload started
	static char s_aFetchCode[16] = "";
	// a preset as one line of text in the clipboard, to send to others
	const auto ExportToClipboard = [&](int Index) {
		const std::string Text = Eyes.ExportPreset(Index);
		if(Text.empty())
		{
			SetStatus(true, EyesText("Не получилось экспортировать пресет", "Could not export the preset"));
			return;
		}
		Input()->SetClipboardText(Text.c_str());
		const CCustomEyes::SPreset &Preset = Eyes.Presets()[Index];
		char aUrl[512];
		if(GameClient()->m_FreedomService.Url("/v1/eyes", aUrl, sizeof(aUrl)) && !s_pShareRequest)
		{
			// the short code comes from the service, the long line stays in the clipboard until then
			s_ShareCode = Preset.m_aCode;
			s_pShareRequest = HttpPost(aUrl, reinterpret_cast<const unsigned char *>(Text.data()), Text.size());
			s_pShareRequest->HeaderString("Content-Type", "text/plain; charset=utf-8");
			s_pShareRequest->Timeout(CTimeout{10000, 0, 500, 10});
			s_pShareRequest->LogProgress(HTTPLOG::FAILURE);
			s_pShareRequest->FailOnErrorStatus(false);
			Http()->Run(s_pShareRequest);
			SetStatus(false, EyesText("Получаю код пресета...", "Getting the preset code..."));
			return;
		}
		char aMessage[256];
		str_format(aMessage, sizeof(aMessage), EyesText("Скопировано: %s (%s). Отправь эту строку, у друга: «Импорт»", "Copied: %s (%s). Send this line, your friend presses \"Import\""), Preset.m_Name.c_str(), Preset.m_aCode);
		SetStatus(false, aMessage);
	};
	const auto PutOn = [&](int Index) {
		if(Index == Eyes.AppliedPreset())
			return;
		EyesEditorPushDesignUndo(); // Undo brings back the eyes from before
		Eyes.ApplyPreset(Index);
	};

	// Freedom: 8 character codes through the Freedom Client service: export uploads the preset and
	// copies its code, import of a code downloads the preset
	if(s_pShareRequest && s_pShareRequest->Done())
	{
		const int Index = Eyes.FindPreset(s_ShareCode.c_str());
		const char *pCode = nullptr;
		json_value *pRoot = s_pShareRequest->State() == EHttpState::DONE && s_pShareRequest->StatusCode() == 200 ? s_pShareRequest->ResultJson() : nullptr;
		if(pRoot)
		{
			const json_value *pValue = json_object_get(pRoot, "code");
			if(pValue->type == json_string && CCustomEyes::IsShareCode(json_string_get(pValue)))
				pCode = json_string_get(pValue);
		}
		if(pCode && Index >= 0)
		{
			Eyes.SetPresetCode(Index, pCode);
			Input()->SetClipboardText(pCode);
			char aMessage[256];
			str_format(aMessage, sizeof(aMessage), EyesText("Код пресета %s скопирован: отправь его, у друга «Импорт»", "Preset code %s copied: send it, your friend presses \"Import\""), pCode);
			SetStatus(false, aMessage);
		}
		else
			SetStatus(true, EyesText("Сервис недоступен: в буфере длинная строка пресета, её тоже можно отправить", "The service is unavailable: the long preset line is in the clipboard, it can be sent too"));
		if(pRoot)
			json_value_free(pRoot);
		s_pShareRequest = nullptr;
	}
	if(s_pFetchRequest && s_pFetchRequest->Done())
	{
		if(s_pFetchRequest->State() == EHttpState::DONE && s_pFetchRequest->StatusCode() == 200)
		{
			unsigned char *pData = nullptr;
			size_t Size = 0;
			s_pFetchRequest->Result(&pData, &Size);
			const std::string Text(reinterpret_cast<const char *>(pData), pData ? Size : 0);
			int Index = -1;
			const CCustomEyes::EImportResult Result = Eyes.ImportPreset(Text.c_str(), &Index);
			if(Result == CCustomEyes::IMPORT_INVALID)
				SetStatus(true, EyesText("Пресет по этому коду повреждён", "The preset of this code is broken"));
			else
			{
				Eyes.SetPresetCode(Index, s_aFetchCode);
				PutOn(Index);
				char aMessage[256];
				str_format(aMessage, sizeof(aMessage), Result == CCustomEyes::IMPORT_ADDED ? EyesText("Импортировано и надето: %s", "Imported and put on: %s") : EyesText("Этот пресет уже есть, надет: %s", "You have this preset already, put on: %s"), Eyes.Presets()[Index].m_Name.c_str());
				SetStatus(false, aMessage);
			}
		}
		else if(s_pFetchRequest->StatusCode() == 404)
			SetStatus(true, EyesText("Нет пресета с таким кодом", "No preset with this code"));
		else
			SetStatus(true, EyesText("Сервис недоступен, попробуй позже", "The service is unavailable, try later"));
		s_pFetchRequest = nullptr;
	}

	// the top bar: the title | random, import, export, save the current eyes, undo
	CUIRect TopBar, StatusLine, List, Title, RandomButton, ImportButton, ExportButton, SaveButton, UndoButton;
	MainView.HSplitTop(22.0f, &TopBar, &List);
	List.HSplitTop(2.0f, nullptr, &List);
	List.HSplitTop(14.0f, &StatusLine, &List);
	List.HSplitTop(4.0f, nullptr, &List);
	TopBar.VSplitRight(90.0f, &TopBar, &UndoButton);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	TopBar.VSplitRight(160.0f, &TopBar, &SaveButton);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	TopBar.VSplitRight(90.0f, &TopBar, &ExportButton);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	TopBar.VSplitRight(90.0f, &TopBar, &ImportButton);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	TopBar.VSplitRight(100.0f, &Title, &RandomButton);
	Ui()->DoLabel(&Title, EyesText("Пресеты глаз", "Eyes presets"), 16.0f, TEXTALIGN_ML, {.m_MaxWidth = Title.w});

	static CButtonContainer s_RandomButton;
	if(DoButton_Menu(&s_RandomButton, EyesText("Случайные", "Random"), 0, &RandomButton))
	{
		const int Index = Eyes.AddRandomPreset();
		PutOn(Index);
		char aMessage[256];
		str_format(aMessage, sizeof(aMessage), EyesText("Новые случайные глаза: %s", "New random eyes: %s"), Eyes.Presets()[Index].m_Name.c_str());
		SetStatus(false, aMessage);
	}
	GameClient()->m_Tooltips.DoToolTip(&s_RandomButton, &RandomButton, EyesText("Случайные глаза для всех выражений: каждый раз новые цвета, форма и место", "Random eyes for every emote: new colors, shape and place every time"));

	static CButtonContainer s_ImportButton;
	if(DoButton_Menu(&s_ImportButton, EyesText("Импорт", "Import"), 0, &ImportButton))
	{
		const std::string Clipboard = Input()->GetClipboardText();
		char aTrimmed[64];
		str_copy(aTrimmed, str_utf8_skip_whitespaces(Clipboard.c_str()));
		str_utf8_trim_right(aTrimmed);
		int Index = -1;
		char aUrl[512];
		char aPath[64];
		str_format(aPath, sizeof(aPath), "/v1/eyes/%s", aTrimmed);
		const int ExistingIndex = CCustomEyes::IsShareCode(aTrimmed) ? Eyes.FindPreset(aTrimmed) : -1;
		const CCustomEyes::EImportResult Result = CCustomEyes::IsShareCode(aTrimmed) ? CCustomEyes::IMPORT_INVALID : Eyes.ImportPreset(Clipboard.c_str(), &Index);
		if(ExistingIndex >= 0)
		{
			PutOn(ExistingIndex);
			char aMessage[256];
			str_format(aMessage, sizeof(aMessage), EyesText("Этот пресет уже есть, надет: %s", "You have this preset already, put on: %s"), Eyes.Presets()[ExistingIndex].m_Name.c_str());
			SetStatus(false, aMessage);
		}
		else if(CCustomEyes::IsShareCode(aTrimmed) && GameClient()->m_FreedomService.Url(aPath, aUrl, sizeof(aUrl)))
		{
			if(!s_pFetchRequest)
			{
				str_copy(s_aFetchCode, aTrimmed);
				s_pFetchRequest = HttpGet(aUrl);
				s_pFetchRequest->Timeout(CTimeout{10000, 0, 500, 10});
				s_pFetchRequest->LogProgress(HTTPLOG::FAILURE);
				s_pFetchRequest->FailOnErrorStatus(false);
				Http()->Run(s_pFetchRequest);
				SetStatus(false, EyesText("Загружаю пресет по коду...", "Loading the preset of the code..."));
			}
		}
		else if(Result == CCustomEyes::IMPORT_INVALID)
		{
			SetStatus(true, EyesText("В буфере обмена нет пресета глаз: скопируй код из 8 символов или строку FCEYES1:... и нажми снова", "No eyes preset in the clipboard: copy the 8 character code or the FCEYES1:... line and press again"));
		}
		else
		{
			PutOn(Index);
			char aMessage[256];
			str_format(aMessage, sizeof(aMessage), Result == CCustomEyes::IMPORT_ADDED ? EyesText("Импортировано и надето: %s", "Imported and put on: %s") : EyesText("Этот пресет уже есть, надет: %s", "You have this preset already, put on: %s"), Eyes.Presets()[Index].m_Name.c_str());
			SetStatus(false, aMessage);
		}
	}
	GameClient()->m_Tooltips.DoToolTip(&s_ImportButton, &ImportButton, EyesText("Скопируй код пресета (8 символов) или строку FCEYES1:..., которые тебе прислали, и нажми: пресет добавится и наденется", "Copy the preset code (8 characters) or the FCEYES1:... line you were sent and press: the preset is added and put on"));

	static CButtonContainer s_ExportButton;
	if(DoButton_Menu(&s_ExportButton, EyesText("Экспорт", "Export"), 0, &ExportButton))
	{
		int Index = Eyes.AppliedPreset();
		if(Index < 0)
			Index = Eyes.AddPreset(); // the eyes you wear become a preset first
		ExportToClipboard(Index);
	}
	GameClient()->m_Tooltips.DoToolTip(&s_ExportButton, &ExportButton, EyesText("Скопировать надетые глаза одной строкой, чтобы отправить другим (не из пресета: сначала сохранятся в пресеты)", "Copy the eyes you wear as one line to send to others (not a preset yet: saved to the presets first)"));

	static CButtonContainer s_SaveCurrentButton;
	if(DoButton_Menu(&s_SaveCurrentButton, EyesText("Сохранить текущие", "Save the current ones"), 0, &SaveButton))
	{
		const int Index = Eyes.AddPreset();
		char aMessage[256];
		str_format(aMessage, sizeof(aMessage), EyesText("Сохранено: %s", "Saved: %s"), Eyes.Presets()[Index].m_Name.c_str());
		SetStatus(false, aMessage);
	}
	GameClient()->m_Tooltips.DoToolTip(&s_SaveCurrentButton, &SaveButton, EyesText("Глаза, которые сейчас на тебе, станут новым пресетом", "The eyes you wear now become a new preset"));

	static CButtonContainer s_UndoButton;
	if(DoButton_Menu(&s_UndoButton, EyesText("Отменить", "Undo"), 0, &UndoButton))
		EyesEditorUndo(false);
	GameClient()->m_Tooltips.DoToolTip(&s_UndoButton, &UndoButton, EyesText("Вернуть глаза, которые были до выбора пресета (Ctrl+Z)", "Back to the eyes you had before the preset (Ctrl+Z)"));
	if(CLineInput::GetActiveInput() == nullptr && Input()->ModifierIsPressed() && Input()->KeyPress(KEY_Z))
		EyesEditorUndo(Input()->ShiftIsPressed());

	// the result of the last action, for a few seconds
	if(Editor.m_aPresetsStatus[0] != '\0' && Now - Editor.m_PresetsStatusTime < 6.0f)
	{
		const float Fade = std::clamp((6.0f - (Now - Editor.m_PresetsStatusTime)) / 1.0f, 0.0f, 1.0f);
		TextRender()->TextColor(Editor.m_PresetsStatusError ? ColorRGBA(1.0f, 0.45f, 0.45f, Fade) : ColorRGBA(0.5f, 1.0f, 0.6f, Fade));
		Ui()->DoLabel(&StatusLine, Editor.m_aPresetsStatus, 11.0f, TEXTALIGN_ML, {.m_MaxWidth = StatusLine.w});
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}

	std::vector<CCustomEyes::SPreset> &vPresets = Eyes.Presets();
	if(vPresets.empty())
	{
		CUIRect Hint;
		List.HMargin((List.h - 40.0f) / 2.0f, &Hint);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.6f);
		Ui()->DoLabel(&Hint, EyesText("Пресетов пока нет: нарисуй глаза в редакторе и нажми «В пресеты», нажми «Случайные» или импортируй чужие", "No presets yet: draw eyes in the editor and press \"To presets\", press \"Random\" or import someone's"), 14.0f, TEXTALIGN_MC, {.m_MaxWidth = Hint.w});
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		return;
	}

	static CListBox s_ListBox;
	const int OldSelected = Eyes.AppliedPreset();
	int PendingEdit = -1;
	int PendingDelete = -1;
	s_ListBox.DoStart(104.0f, vPresets.size(), 4, 2, OldSelected, &List);
	for(size_t i = 0; i < vPresets.size(); ++i)
	{
		CCustomEyes::SPreset &Preset = vPresets[i];
		const CListboxItem Item = s_ListBox.DoNextItem(&Preset.m_ListId, OldSelected == (int)i);
		if(!Item.m_Visible)
			continue;

		// your tee with these eyes, looking at the mouse; the name and the code under it
		CUIRect TeeArea, NameLabel, CodeLabel;
		Item.m_Rect.HSplitBottom(14.0f, &TeeArea, &CodeLabel);
		TeeArea.HSplitBottom(16.0f, &TeeArea, &NameLabel);
		CTeeRenderInfo Info = OwnSkinInfo;
		Info.m_Size = std::min(TeeArea.h * 0.9f, 64.0f);
		Info.m_pCustomEyes = Eyes.PresetRender((int)i);
		vec2 OffsetToMid;
		CRenderTools::GetRenderTeeOffsetToRenderedTee(CAnimState::GetIdle(), &Info, OffsetToMid);
		const vec2 TeePos = vec2(TeeArea.x + TeeArea.w / 2.0f, TeeArea.y + TeeArea.h / 2.0f + OffsetToMid.y);
		const vec2 Delta = Ui()->MousePos() - TeePos;
		RenderTools()->RenderTee(CAnimState::GetIdle(), &Info, EMOTE_NORMAL, length(Delta) > 1.0f ? normalize(Delta) : vec2(1.0f, 0.0f), TeePos);
		Ui()->DoLabel(&NameLabel, Preset.m_Name.c_str(), 12.0f, TEXTALIGN_MC, {.m_MaxWidth = NameLabel.w});
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.45f);
		Ui()->DoLabel(&CodeLabel, Preset.m_aCode, 9.0f, TEXTALIGN_MC, {.m_MaxWidth = CodeLabel.w});
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		// edit (top left): put them on and open the editor; export and delete (top right)
		CUIRect Icons, EditIcon, ExportIcon, DeleteIcon;
		Item.m_Rect.HSplitTop(20.0f, &Icons, nullptr);
		Icons.VSplitLeft(20.0f, &EditIcon, &Icons);
		Icons.VSplitRight(20.0f, &Icons, &DeleteIcon);
		Icons.VSplitRight(20.0f, nullptr, &ExportIcon);
		const bool Armed = Editor.m_DeleteArmed == (int)i;
		const void *pHot = Ui()->HotItem();
		if(Armed || pHot == &Preset.m_ListId || pHot == &Preset.m_EditButtonId || pHot == &Preset.m_ExportButtonId || pHot == &Preset.m_DeleteButtonId)
		{
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
			TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, pHot == &Preset.m_EditButtonId ? 1.0f : 0.6f));
			Ui()->DoLabel(&EditIcon, FontIcon::PENCIL, 11.0f, TEXTALIGN_MC);
			TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, pHot == &Preset.m_ExportButtonId ? 1.0f : 0.6f));
			Ui()->DoLabel(&ExportIcon, FontIcon::COPY, 11.0f, TEXTALIGN_MC);
			TextRender()->TextColor(Armed ? ColorRGBA(1.0f, 0.3f, 0.3f, 1.0f) : ColorRGBA(1.0f, 1.0f, 1.0f, pHot == &Preset.m_DeleteButtonId ? 1.0f : 0.6f));
			Ui()->DoLabel(&DeleteIcon, FontIcon::TRASH, 11.0f, TEXTALIGN_MC);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
			TextRender()->SetRenderFlags(0);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		}
		if(Ui()->DoButtonLogic(&Preset.m_EditButtonId, 0, &EditIcon, BUTTONFLAG_LEFT))
			PendingEdit = (int)i;
		GameClient()->m_Tooltips.DoToolTip(&Preset.m_EditButtonId, &EditIcon, EyesText("Надеть и открыть в редакторе", "Put them on and open the editor"));
		if(Ui()->DoButtonLogic(&Preset.m_ExportButtonId, 0, &ExportIcon, BUTTONFLAG_LEFT))
			ExportToClipboard((int)i);
		GameClient()->m_Tooltips.DoToolTip(&Preset.m_ExportButtonId, &ExportIcon, EyesText("Экспорт: скопировать строку, чтобы отправить другим", "Export: copy the line to send to others"));
		if(Ui()->DoButtonLogic(&Preset.m_DeleteButtonId, 0, &DeleteIcon, BUTTONFLAG_LEFT))
		{
			if(Armed)
				PendingDelete = (int)i;
			else
			{
				Editor.m_DeleteArmed = (int)i;
				Editor.m_DeleteArmedTime = Now;
			}
		}
		GameClient()->m_Tooltips.DoToolTip(&Preset.m_DeleteButtonId, &DeleteIcon, Armed ? EyesText("Нажми ещё раз, чтобы удалить", "Click again to delete") : EyesText("Удалить пресет", "Delete the preset"));
	}
	const int NewSelected = s_ListBox.DoEnd();

	// changes after the list: the presets must not change while it is drawn
	if(PendingDelete >= 0)
	{
		Eyes.DeletePreset(PendingDelete);
		Editor.m_DeleteArmed = -1;
	}
	else if(PendingEdit >= 0)
	{
		PutOn(PendingEdit);
		Editor.m_PresetsOpen = false;
		Editor.m_Open = true;
		Editor.m_Selected = -1;
	}
	else if(NewSelected != OldSelected && NewSelected >= 0 && NewSelected < (int)vPresets.size())
	{
		PutOn(NewSelected); // a click on a preset puts it on
	}
}
