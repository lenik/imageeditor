#pragma once

#include "EditorTypes.h"

#include <vector>
#include <wx/bitmap.h>
#include <wx/colour.h>
#include <wx/scrolwin.h>

class Document;
class MainFrame;

class CanvasPanel : public wxScrolledWindow {
 public:
  CanvasPanel(MainFrame* host, wxWindow* parent, wxWindowID id = wxID_ANY);

  void SetDocument(Document* doc);
  Document* GetDocument() const { return m_doc; }

  void SetTool(ToolId t);
  ToolId GetTool() const { return m_tool; }

  void SetForeground(const wxColour& c) { m_fg = c; }
  wxColour GetForeground() const { return m_fg; }

  void SetBrushSize(int s) { m_brushSize = std::max(1, s); }
  int GetBrushSize() const { return m_brushSize; }

  void SetZoom(double z);
  double GetZoom() const { return m_zoom; }

  void RefreshCanvas();
  void MarkCompositeDirty();

  bool HasSelection() const;
  wxRect SelectionInDoc() const;
  void ClearSelection();

  void SetEyedropperMode(EyedropperSampleMode m) { m_eyeMode = m; }
  EyedropperSampleMode GetEyedropperMode() const { return m_eyeMode; }

  void SetPaintTargetMask(bool m) { m_paintMask = m; }
  bool PaintTargetMask() const { return m_paintMask; }

 private:
  void OnPaint(wxPaintEvent& e);
  void OnMouseDown(wxMouseEvent& e);
  void OnMouseMove(wxMouseEvent& e);
  void OnMouseUp(wxMouseEvent& e);
  void OnMouseWheel(wxMouseEvent& e);
  void OnSize(wxSizeEvent& e);
  void OnChar(wxKeyEvent& e);
  void OnRightDown(wxMouseEvent& e);
  void OnLeaveWindow(wxMouseEvent& e);
  void OnScrollWin(wxScrollWinEvent& e);

  wxPoint ClientToDoc(wxPoint clientPt) const;
  wxPoint DocToClient(wxPoint docPt) const;

  wxImage MakeDisplayImage() const;
  void EnsureViewBitmap();

  void DrawBrushLine(wxImage& layer, wxPoint a, wxPoint b);
  void DrawCloneLine(wxImage& snap, wxImage& layer, wxPoint a, wxPoint b, wxPoint offset, int radius, bool hard);
  void DrawMaskBrushLine(wxImage& mask, wxPoint a, wxPoint b);
  void StampDisc(wxImage& layer, int cx, int cy, int radius, bool hard, bool erase);
  void StampCloneDisc(wxImage& snap, wxImage& layer, int cx, int cy, int radius, bool hard, wxPoint offset);
  void StampBlurDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius);
  void StampSharpenDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius);
  void StampSmudgeDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius, wxPoint pull);
  void StampHealingDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius, wxPoint offset);
  void DrawEffectBrushLine(wxImage& snap, wxImage& layer, wxPoint a, wxPoint b, int radius, wxPoint smudgePull);
  void StampMaskDisc(wxImage& mask, int cx, int cy, int radius, bool erase);
  void DrawShapeRect(wxImage& layer, wxRect r, bool ellipse, const wxColour& fill);
  static void ApplyShift(const wxImage& snapshot, wxImage& dest, int dx, int dy);
  wxColour SampleComposite(wxPoint docPt) const;

  MainFrame* m_host;
  Document* m_doc{nullptr};
  ToolId m_tool{ToolId::Brush};
  wxColour m_fg{0, 0, 0, 255};
  int m_brushSize{24};
  double m_zoom{1.0};

  bool m_dragging{false};
  wxPoint m_lastDoc;
  wxImage m_editSnapshot;
  wxImage m_editSnapshotMask;
  int m_editLayer{-1};

  bool m_selecting{false};
  wxPoint m_selAnchorDoc;
  wxRect m_selectionDoc;
  bool m_hasSelection{false};
  bool m_selectionIsEllipse{false};

  bool m_lassoDragging{false};
  bool m_shapeDragging{false};
  wxPoint m_shapeAnchorDoc;

  std::vector<wxPoint> m_polyPoints;
  std::vector<wxPoint> m_lassoPoints;

  EyedropperSampleMode m_eyeMode{EyedropperSampleMode::Point};
  bool m_paintMask{false};

  bool m_cloneSourceValid{false};
  wxPoint m_cloneSrcDoc;
  wxPoint m_cloneBrushOrigin;
  wxPoint m_cloneOffset;

  bool m_healSourceValid{false};
  wxPoint m_healSrcDoc;
  wxPoint m_healBrushOrigin;
  wxPoint m_healOffset;

  wxPoint m_moveOriginDoc;

  bool m_viewCacheDirty{true};
  wxBitmap m_viewCache;

  wxDECLARE_EVENT_TABLE();
};
