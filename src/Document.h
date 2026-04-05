#pragma once

#include "EditorTypes.h"
#include "Layer.h"

#include <cstddef>
#include <memory>
#include <vector>
#include <wx/arrstr.h>
#include <wx/gdicmn.h>
#include <wx/string.h>

class wxInputStream;
class wxOutputStream;

class Document {
 public:
  Document() = default;

  int Width() const { return m_width; }
  int Height() const { return m_height; }
  double DpiX() const { return m_dpiX; }
  double DpiY() const { return m_dpiY; }
  void SetDpi(double x, double y) {
    m_dpiX = x;
    m_dpiY = y;
  }

  ColorMode GetColorMode() const { return m_colorMode; }
  void SetColorMode(ColorMode m) { m_colorMode = m; }

  const wxString& Author() const { return m_author; }
  void SetAuthor(const wxString& v) { m_author = v; }
  const wxString& Description() const { return m_description; }
  void SetDescription(const wxString& v) { m_description = v; }

  void New(int width, int height);
  bool ImportFlatten(const wxString& path, wxString* err = nullptr);
  bool OpenImagePaths(const wxArrayString& paths, wxString* err = nullptr);
  bool ExportFlattened(const wxString& path, int qualityJpeg, wxString* err = nullptr) const;

  /// Native layered project (PNG payloads, magic IED1).
  bool SaveProjectFile(const wxString& path, wxString* err = nullptr) const;
  bool LoadProjectFile(const wxString& path, wxString* err = nullptr);
  bool SaveProjectToMemory(std::vector<unsigned char>& out, wxString* err = nullptr) const;
  bool LoadProjectFromMemory(const unsigned char* data, size_t len, wxString* err = nullptr);

  size_t LayerCount() const { return m_layers.size(); }
  RasterLayer* Layer(size_t i);
  const RasterLayer* Layer(size_t i) const;

  int ActiveLayerIndex() const { return m_active; }
  void SetActiveLayerIndex(int i);
  void AddLayer(const wxString& name = "Layer");
  void DuplicateActiveLayer();
  void RemoveActiveLayer();
  void MoveLayer(size_t from, size_t to);
  void CropToRect(const wxRect& rect);

  wxImage CompositeImage() const;

  void SyncSelectionMaskSize();
  wxImage& SelectionMask() { return m_selectionMask; }
  const wxImage& SelectionMask() const { return m_selectionMask; }
  bool HasSelectionMask() const;
  wxRect SelectionBounds() const;
  void ClearSelectionMask();
  SelectionCombineMode GetSelectionCombineMode() const { return m_selCombine; }
  void SetSelectionCombineMode(SelectionCombineMode m) { m_selCombine = m; }
  int GetSelectionFeatherPx() const { return m_selFeatherPx; }
  void SetSelectionFeatherPx(int px) { m_selFeatherPx = std::max(0, px); }

  const std::vector<int>& VerticalGuides() const { return m_vGuides; }
  const std::vector<int>& HorizontalGuides() const { return m_hGuides; }
  void AddVerticalGuide(int x);
  void AddHorizontalGuide(int y);
  void ClearGuides();

  bool ShowGrid() const { return m_showGrid; }
  void SetShowGrid(bool v) { m_showGrid = v; }
  int GridSpacing() const { return m_gridSpacing; }
  void SetGridSpacing(int s) { m_gridSpacing = std::max(2, s); }
  bool SnapToGuides() const { return m_snapToGuides; }
  void SetSnapToGuides(bool v) { m_snapToGuides = v; }
  bool SnapToGrid() const { return m_snapToGrid; }
  void SetSnapToGrid(bool v) { m_snapToGrid = v; }

  bool ShowRulers() const { return m_showRulers; }
  void SetShowRulers(bool v) { m_showRulers = v; }

  int GetWandTolerance() const { return m_wandTolerance; }
  void SetWandTolerance(int t) {
    if (t < 0)
      m_wandTolerance = 0;
    else if (t > 255)
      m_wandTolerance = 255;
    else
      m_wandTolerance = t;
  }

  int SnapCoord(int docCoord, bool horizontal) const;

 private:
  bool WriteProjectStream(wxOutputStream& os, wxString* err) const;
  bool ReadProjectStream(wxInputStream& is, wxString* err);

  static void BlendSourceOver(wxImage& acc, const wxImage& src, unsigned char layerOpacity,
                              BlendMode mode);
  void BlendRasterOnto(wxImage& acc, const RasterLayer& L) const;

  int m_width{0};
  int m_height{0};
  double m_dpiX{72.0};
  double m_dpiY{72.0};
  ColorMode m_colorMode{ColorMode::RGB};
  wxString m_author;
  wxString m_description;

  std::vector<std::unique_ptr<RasterLayer>> m_layers;
  int m_active{0};

  wxImage m_selectionMask;
  SelectionCombineMode m_selCombine{SelectionCombineMode::New};
  int m_selFeatherPx{0};

  std::vector<int> m_vGuides;
  std::vector<int> m_hGuides;
  bool m_showGrid{false};
  int m_gridSpacing{8};
  bool m_snapToGuides{true};
  bool m_snapToGrid{false};
  bool m_showRulers{true};
  int m_wandTolerance{32};
};
