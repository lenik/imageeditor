#include "MainFrame.h"

#include "CanvasPanel.h"
#include "Layer.h"
#include "PixOps.h"

#include <wx/aboutdlg.h>
#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/aui/auibar.h>
#include <wx/aui/auibook.h>
#include <wx/clrpicker.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/filedlg.h>
#include <wx/image.h>
#include <wx/msgdlg.h>
#include <wx/numdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/checkbox.h>
#include <wx/choicdlg.h>
#include <wx/dcclient.h>
#include <wx/dirdlg.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/textdlg.h>
#include <wx/dialog.h>
#include <wx/stdpaths.h>
#include <wx/datetime.h>
#include <wx/timer.h>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>

namespace {

wxBitmap ToolBitmapOrPlaceholder(wxArtID art) {
  wxBitmap bmp = wxArtProvider::GetBitmap(art, wxART_TOOLBAR, wxSize(20, 20));
  if (bmp.IsOk()) return bmp;
  wxImage img(20, 20);
  for (int y = 0; y < 20; ++y) {
    for (int x = 0; x < 20; ++x) {
      img.SetRGB(x, y, 120, 122, 128);
    }
  }
  return wxBitmap(img);
}

wxString AutosaveProjectPath() {
  wxFileName fn(wxStandardPaths::Get().GetUserDataDir(), "autosave.ied");
  return fn.GetFullPath();
}

int SwatchGridHeightPx(size_t n) {
  constexpr int cols = 6;
  constexpr int rowH = 24;
  const int rows = static_cast<int>((n + cols - 1) / cols);
  return std::max(32, rows * rowH + 8);
}

wxImage FlattenAlphaOnWhite(const wxImage& src) {
  if (!src.IsOk() || !src.HasAlpha()) return src.Copy();
  const int w = src.GetWidth();
  const int h = src.GetHeight();
  wxImage rgb(w, h);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const unsigned char a = src.GetAlpha(x, y);
      const unsigned char r = src.GetRed(x, y);
      const unsigned char g = src.GetGreen(x, y);
      const unsigned char b = src.GetBlue(x, y);
      const float af = a / 255.f;
      rgb.SetRGB(x, y, static_cast<unsigned char>(r * af + 255 * (1 - af) + 0.5f),
                 static_cast<unsigned char>(g * af + 255 * (1 - af) + 0.5f),
                 static_cast<unsigned char>(b * af + 255 * (1 - af) + 0.5f));
    }
  }
  return rgb;
}

bool ImagesEqual(const wxImage& a, const wxImage& b) {
  if (!a.IsOk() || !b.IsOk()) return a.IsOk() == b.IsOk();
  if (a.GetWidth() != b.GetWidth() || a.GetHeight() != b.GetHeight()) return false;
  if (a.HasAlpha() != b.HasAlpha()) return false;
  const size_t n = static_cast<size_t>(a.GetWidth() * a.GetHeight());
  if (std::memcmp(a.GetData(), b.GetData(), n * 3) != 0) return false;
  if (a.HasAlpha() && std::memcmp(a.GetAlpha(), b.GetAlpha(), n) != 0) return false;
  return true;
}

wxImage PasteCenteredOnCanvas(const wxImage& piece, int docW, int docH) {
  wxImage out(docW, docH);
  if (!out.IsOk()) return out;
  out.InitAlpha();
  unsigned char* a = out.GetAlpha();
  const int n = docW * docH;
  for (int i = 0; i < n; ++i) a[i] = 0;
  const int ox = (docW - piece.GetWidth()) / 2;
  const int oy = (docH - piece.GetHeight()) / 2;
  const int pw = piece.GetWidth();
  const int ph = piece.GetHeight();
  for (int y = 0; y < ph; ++y) {
    for (int x = 0; x < pw; ++x) {
      const int dx = ox + x;
      const int dy = oy + y;
      if (dx < 0 || dy < 0 || dx >= docW || dy >= docH) continue;
      const unsigned char sa = piece.HasAlpha() ? piece.GetAlpha(x, y) : 255;
      if (sa == 0) continue;
      out.SetRGB(dx, dy, piece.GetRed(x, y), piece.GetGreen(x, y), piece.GetBlue(x, y));
      out.SetAlpha(dx, dy, sa);
    }
  }
  return out;
}

wxImage ScaleAndRotateImage(const wxImage& src, double scalePct, double rotDeg) {
  if (!src.IsOk()) return {};
  const int nw = std::max(1, static_cast<int>(src.GetWidth() * scalePct / 100.0 + 0.5));
  const int nh = std::max(1, static_cast<int>(src.GetHeight() * scalePct / 100.0 + 0.5));
  wxImage scaled = src.Scale(nw, nh, wxIMAGE_QUALITY_BOX_AVERAGE);
  if (!scaled.IsOk()) return {};
  if (std::fabs(rotDeg) < 1e-3) return scaled;
  wxPoint c(nw / 2, nh / 2);
  wxPoint ofs;
  return scaled.Rotate(rotDeg * 3.14159265358979323846 / 180.0, c, true, &ofs);
}

}  // namespace

namespace MainFrameIds {
constexpr int kToolFirst = wxID_HIGHEST + 300;
constexpr int kToolLast = kToolFirst + static_cast<int>(ToolId::SharpenTool);
constexpr int kImageCrop = wxID_HIGHEST + 400;
constexpr int kSelectClear = wxID_HIGHEST + 401;
constexpr int kViewGrid = wxID_HIGHEST + 402;
constexpr int kViewGuidesClear = wxID_HIGHEST + 403;
constexpr int kLayerAddMask = wxID_HIGHEST + 404;
constexpr int kFilterGauss = wxID_HIGHEST + 500;
constexpr int kFilterUnsharp = wxID_HIGHEST + 501;
constexpr int kFilterEdge = wxID_HIGHEST + 502;
constexpr int kAdjBC = wxID_HIGHEST + 510;
constexpr int kAdjDesat = wxID_HIGHEST + 511;
constexpr int kSelCombineFirst = wxID_HIGHEST + 520;
constexpr int kSelFeather = wxID_HIGHEST + 524;
constexpr int kSelWandTol = wxID_HIGHEST + 530;
constexpr int kEditEyeFirst = wxID_HIGHEST + 540;
constexpr int kEditSnapshot = wxID_HIGHEST + 543;
constexpr int kViewRulers = wxID_HIGHEST + 544;
constexpr int kViewSnapGrid = wxID_HIGHEST + 545;
constexpr int kViewSnapGuides = wxID_HIGHEST + 546;
constexpr int kViewGridSpacing = wxID_HIGHEST + 547;
constexpr int kGuideV = wxID_HIGHEST + 548;
constexpr int kGuideH = wxID_HIGHEST + 549;
constexpr int kLayerInvertMask = wxID_HIGHEST + 550;
constexpr int kLayerMaskEnabledMenu = wxID_HIGHEST + 551;
constexpr int kTransform = wxID_HIGHEST + 552;
constexpr int kFilterMotion = wxID_HIGHEST + 560;
constexpr int kFilterRadial = wxID_HIGHEST + 561;
constexpr int kFilterNoise = wxID_HIGHEST + 562;
constexpr int kFilterReduceNoise = wxID_HIGHEST + 563;
constexpr int kFilterEmboss = wxID_HIGHEST + 564;
constexpr int kFilterOil = wxID_HIGHEST + 565;
constexpr int kAdjLevels = wxID_HIGHEST + 570;
constexpr int kAdjHueSat = wxID_HIGHEST + 571;
constexpr int kAdjExposure = wxID_HIGHEST + 572;
constexpr int kFileDocInfo = wxID_HIGHEST + 580;
constexpr int kFileBatch = wxID_HIGHEST + 581;
constexpr int kAutoScript = wxID_HIGHEST + 582;
constexpr int kPluginStub = wxID_HIGHEST + 583;
constexpr int kFileOpenProject = wxID_HIGHEST + 584;
constexpr int kFileSaveProject = wxID_HIGHEST + 585;
constexpr int kFileAutosaveInfo = wxID_HIGHEST + 586;
  constexpr int kEditTabletInfo = wxID_HIGHEST + 587;
  constexpr int kAdjCurves = wxID_HIGHEST + 588;
  constexpr int kAutosaveTimer = wxID_HIGHEST + 590;
  constexpr int kEditCopyMerged = wxID_HIGHEST + 591;
  constexpr int kAdjColorBalance = wxID_HIGHEST + 592;
  /// Custom IDs (not wxID_ZOOM_* / wxID_REFRESH): GTK+ lacks stock labels for those and asserts.
  constexpr int kMenuZoomIn = wxID_HIGHEST + 593;
  constexpr int kMenuZoomOut = wxID_HIGHEST + 594;
  constexpr int kMenuZoomReset = wxID_HIGHEST + 595;
}  // namespace MainFrameIds

namespace {
constexpr size_t kMaxDocSnapshots = 24;
}

namespace {

int ToolToId(ToolId t) {
  return MainFrameIds::kToolFirst + static_cast<int>(t);
}

ToolId IdToTool(int id) {
  return static_cast<ToolId>(id - MainFrameIds::kToolFirst);
}

wxString ToolLabel(ToolId t) {
  switch (t) {
    case ToolId::Move:
      return _("Move");
    case ToolId::RectSelect:
      return _("Rectangle select");
    case ToolId::EllipseSelect:
      return _("Ellipse select");
    case ToolId::Brush:
      return _("Brush");
    case ToolId::Pencil:
      return _("Pencil");
    case ToolId::Eraser:
      return _("Eraser");
    case ToolId::Eyedropper:
      return _("Eyedropper");
    case ToolId::Crop:
      return _("Crop");
    case ToolId::Line:
      return _("Line");
    case ToolId::Text:
      return _("Text");
    case ToolId::Lasso:
      return _("Lasso");
    case ToolId::PolygonLasso:
      return _("Polygon lasso");
    case ToolId::MagicWand:
      return _("Magic wand");
    case ToolId::QuickSelect:
      return _("Quick select");
    case ToolId::ShapeRect:
      return _("Shape rectangle");
    case ToolId::ShapeEllipse:
      return _("Shape ellipse");
    case ToolId::CloneStamp:
      return _("Clone stamp");
    case ToolId::HealingBrush:
      return _("Healing brush");
    case ToolId::Smudge:
      return _("Smudge");
    case ToolId::BlurTool:
      return _("Blur");
    case ToolId::SharpenTool:
      return _("Sharpen");
  }
  return _("Tool");
}

}  // namespace

wxBEGIN_EVENT_TABLE(MainFrame, wxFrame)
  EVT_MENU(wxID_NEW, MainFrame::OnNew)
  EVT_MENU(wxID_OPEN, MainFrame::OnOpen)
  EVT_MENU(MainFrameIds::kFileOpenProject, MainFrame::OnOpenProject)
  EVT_MENU(wxID_SAVE, MainFrame::OnSave)
  EVT_MENU(MainFrameIds::kFileSaveProject, MainFrame::OnSaveProject)
  EVT_MENU(MainFrameIds::kFileAutosaveInfo, MainFrame::OnFileAutosaveInfo)
  EVT_MENU(MainFrameIds::kEditTabletInfo, MainFrame::OnTabletInfo)
  EVT_MENU(wxID_EXIT, MainFrame::OnExit)
  EVT_MENU(wxID_UNDO, MainFrame::OnUndo)
  EVT_MENU(wxID_REDO, MainFrame::OnRedo)
  EVT_MENU(wxID_PASTE, MainFrame::OnPaste)
  EVT_MENU(MainFrameIds::kEditCopyMerged, MainFrame::OnCopyMerged)
  EVT_MENU(wxID_ABOUT, MainFrame::OnAbout)
  EVT_MENU(MainFrameIds::kMenuZoomIn, MainFrame::OnZoomIn)
  EVT_MENU(MainFrameIds::kMenuZoomOut, MainFrame::OnZoomOut)
  EVT_MENU(MainFrameIds::kMenuZoomReset, MainFrame::OnZoomReset)
  EVT_MENU(MainFrameIds::kImageCrop, MainFrame::OnCropMenu)
  EVT_MENU(MainFrameIds::kSelectClear, MainFrame::OnSelectClear)
  EVT_MENU_RANGE(MainFrameIds::kSelCombineFirst, MainFrameIds::kSelCombineFirst + 3,
                 MainFrame::OnSelectCombineMode)
  EVT_MENU(MainFrameIds::kSelFeather, MainFrame::OnSelectFeather)
  EVT_MENU(MainFrameIds::kViewGrid, MainFrame::OnViewGrid)
  EVT_MENU(MainFrameIds::kViewGuidesClear, MainFrame::OnViewGuidesClear)
  EVT_MENU(MainFrameIds::kLayerAddMask, MainFrame::OnLayerAddMask)
  EVT_MENU(MainFrameIds::kFilterGauss, MainFrame::OnFilterGaussian)
  EVT_MENU(MainFrameIds::kFilterUnsharp, MainFrame::OnFilterUnsharp)
  EVT_MENU(MainFrameIds::kFilterEdge, MainFrame::OnFilterEdge)
  EVT_MENU(MainFrameIds::kAdjBC, MainFrame::OnAdjBrightnessContrast)
  EVT_MENU(MainFrameIds::kAdjDesat, MainFrame::OnAdjDesaturate)
  EVT_MENU_RANGE(MainFrameIds::kEditEyeFirst, MainFrameIds::kEditEyeFirst + 2, MainFrame::OnEyedropperMode)
  EVT_MENU(MainFrameIds::kEditSnapshot, MainFrame::OnHistorySnapshot)
  EVT_MENU(MainFrameIds::kSelWandTol, MainFrame::OnSelectWandTolerance)
  EVT_MENU(MainFrameIds::kViewRulers, MainFrame::OnViewRulers)
  EVT_MENU(MainFrameIds::kViewSnapGrid, MainFrame::OnViewSnapGrid)
  EVT_MENU(MainFrameIds::kViewSnapGuides, MainFrame::OnViewSnapGuides)
  EVT_MENU(MainFrameIds::kViewGridSpacing, MainFrame::OnViewGridSpacing)
  EVT_MENU(MainFrameIds::kGuideV, MainFrame::OnGuideVertical)
  EVT_MENU(MainFrameIds::kGuideH, MainFrame::OnGuideHorizontal)
  EVT_MENU(MainFrameIds::kLayerInvertMask, MainFrame::OnLayerInvertMask)
  EVT_MENU(MainFrameIds::kLayerMaskEnabledMenu, MainFrame::OnLayerMaskToggleMenu)
  EVT_MENU(MainFrameIds::kTransform, MainFrame::OnTransformDialog)
  EVT_MENU(MainFrameIds::kFilterMotion, MainFrame::OnFilterMotion)
  EVT_MENU(MainFrameIds::kFilterRadial, MainFrame::OnFilterRadial)
  EVT_MENU(MainFrameIds::kFilterNoise, MainFrame::OnFilterNoise)
  EVT_MENU(MainFrameIds::kFilterReduceNoise, MainFrame::OnFilterReduceNoise)
  EVT_MENU(MainFrameIds::kFilterEmboss, MainFrame::OnFilterEmboss)
  EVT_MENU(MainFrameIds::kFilterOil, MainFrame::OnFilterOil)
  EVT_MENU(MainFrameIds::kAdjLevels, MainFrame::OnAdjLevels)
  EVT_MENU(MainFrameIds::kAdjHueSat, MainFrame::OnAdjHueSat)
  EVT_MENU(MainFrameIds::kAdjExposure, MainFrame::OnAdjExposure)
  EVT_MENU(MainFrameIds::kAdjCurves, MainFrame::OnAdjCurves)
  EVT_MENU(MainFrameIds::kAdjColorBalance, MainFrame::OnAdjColorBalance)
  EVT_MENU(MainFrameIds::kFileDocInfo, MainFrame::OnFileDocInfo)
  EVT_MENU(MainFrameIds::kFileBatch, MainFrame::OnFileBatchExport)
  EVT_MENU(MainFrameIds::kAutoScript, MainFrame::OnAutomationScript)
  EVT_MENU(MainFrameIds::kPluginStub, MainFrame::OnPluginStub)
  EVT_MENU_RANGE(MainFrameIds::kToolFirst, MainFrameIds::kToolLast, MainFrame::OnTool)
  EVT_LISTBOX(wxID_ANY, MainFrame::OnLayerList)
  EVT_SLIDER(wxID_ANY, MainFrame::OnOpacityChange)
  EVT_CHOICE(wxID_ANY, MainFrame::OnBlendChange)
  EVT_COLOURPICKER_CHANGED(wxID_ANY, MainFrame::OnColourChange)
wxEND_EVENT_TABLE()

MainFrame::MainFrame()
    : wxFrame(nullptr, wxID_ANY, _("Image Editor"), wxDefaultPosition, wxSize(1280, 800)) {
  const wxIcon icon = wxArtProvider::GetIcon(wxART_NORMAL_FILE);
  if (icon.IsOk()) SetIcon(icon);
  InitDefaultSwatches();
  m_mgr.SetManagedWindow(this);
  BuildMenu();
  BuildLayout();
  CreateStatusBar(2);
  SetStatusText(_("Ready"));
  m_doc.New(1024, 768);
  m_canvas->SetDocument(&m_doc);
  m_history.Clear();
  UpdateLayerList();
  UpdateHistoryList();
  SyncChromeFromLayer();
  for (int i = 0; i < 4; ++i)
    Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateSelectCombine, this, MainFrameIds::kSelCombineFirst + i);
  for (int i = 0; i < 3; ++i)
    Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateEyedropperMode, this, MainFrameIds::kEditEyeFirst + i);
  Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateViewRulers, this, MainFrameIds::kViewRulers);
  Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateViewSnapGrid, this, MainFrameIds::kViewSnapGrid);
  Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateViewSnapGuides, this, MainFrameIds::kViewSnapGuides);
  Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateLayerMaskMenu, this, MainFrameIds::kLayerMaskEnabledMenu);
  m_autosaveTimer.SetOwner(this, MainFrameIds::kAutosaveTimer);
  Bind(wxEVT_TIMER, &MainFrame::OnAutosaveTimer, this, MainFrameIds::kAutosaveTimer);
  m_autosaveTimer.Start(3 * 60 * 1000, wxTIMER_CONTINUOUS);
}

MainFrame::~MainFrame() { m_mgr.UnInit(); }

void MainFrame::BuildMenu() {
  wxMenu* file = new wxMenu;
  file->Append(wxID_NEW, _("&New...\tCtrl-N"));
  file->Append(wxID_OPEN, _("&Open Image(s)...\tCtrl-O"));
  file->Append(MainFrameIds::kFileOpenProject, _("Open &Project...\tCtrl-Shift-O"));
  file->Append(wxID_SAVE, _("&Export Flattened...\tCtrl-S"));
  file->Append(MainFrameIds::kFileSaveProject, _("&Save Project...\tCtrl-Shift-S"));
  file->Append(MainFrameIds::kFileBatch, _("&Batch export folder…"));
  file->AppendSeparator();
  file->Append(MainFrameIds::kFileDocInfo, _("Document &metadata..."));
  file->Append(MainFrameIds::kFileAutosaveInfo, _("&Autosave / recovery..."));
  file->AppendSeparator();
  file->Append(wxID_EXIT, _("E&xit"));

  wxMenu* edit = new wxMenu;
  edit->Append(wxID_UNDO, _("&Undo\tCtrl-Z"));
  edit->Append(wxID_REDO, _("&Redo\tCtrl-Y"));
  edit->Append(wxID_PASTE, _("&Paste as New Layer\tCtrl-V"));
  edit->Append(MainFrameIds::kEditCopyMerged, _("Copy &merged\tCtrl-Shift-C"));
  edit->AppendSeparator();
  wxMenu* eye = new wxMenu;
  eye->AppendRadioItem(MainFrameIds::kEditEyeFirst + 0, _("Eyedropper: &point sample"));
  eye->AppendRadioItem(MainFrameIds::kEditEyeFirst + 1, _("Eyedropper: &3×3 average"));
  eye->AppendRadioItem(MainFrameIds::kEditEyeFirst + 2, _("Eyedropper: &5×5 average"));
  edit->AppendSubMenu(eye, _("&Eyedropper mode"));
  edit->Append(MainFrameIds::kEditSnapshot, _("History &snapshot..."));
  edit->Append(MainFrameIds::kEditTabletInfo, _("&Tablet / pressure..."));
  edit->AppendSeparator();
  edit->Append(MainFrameIds::kMenuZoomIn, _("Zoom &In\tCtrl-+"));
  edit->Append(MainFrameIds::kMenuZoomOut, _("Zoom &Out\tCtrl--"));
  edit->Append(MainFrameIds::kMenuZoomReset, _("Reset &Zoom\tCtrl-0"));

  wxMenu* image = new wxMenu;
  image->Append(MainFrameIds::kImageCrop, _("&Crop to Selection"),
                _("Crop document to the current selection"));
  image->Append(MainFrameIds::kTransform, _("&Transform layer...\tCtrl-T"));

  wxMenu* select = new wxMenu;
  select->Append(MainFrameIds::kSelectClear, _("&Clear selection"));
  select->AppendSeparator();
  wxMenu* comb = new wxMenu;
  comb->AppendRadioItem(MainFrameIds::kSelCombineFirst + 0, _("&New selection"));
  comb->AppendRadioItem(MainFrameIds::kSelCombineFirst + 1, _("&Add to selection"));
  comb->AppendRadioItem(MainFrameIds::kSelCombineFirst + 2, _("&Subtract from selection"));
  comb->AppendRadioItem(MainFrameIds::kSelCombineFirst + 3, _("&Intersect with selection"));
  select->AppendSubMenu(comb, _("Combine &mode"));
  select->Append(MainFrameIds::kSelFeather, _("Selection &feather (px)..."));
  select->Append(MainFrameIds::kSelWandTol, _("&Magic wand / quick select tolerance..."));

  wxMenu* view = new wxMenu;
  view->AppendCheckItem(MainFrameIds::kViewRulers, _("Show &rulers"));
  view->AppendCheckItem(MainFrameIds::kViewGrid, _("Show &grid"));
  view->Append(MainFrameIds::kViewGridSpacing, _("&Grid spacing..."));
  view->AppendCheckItem(MainFrameIds::kViewSnapGrid, _("Snap to &grid"));
  view->AppendCheckItem(MainFrameIds::kViewSnapGuides, _("Snap to &guides"));
  view->Append(MainFrameIds::kGuideV, _("Add &vertical guide..."));
  view->Append(MainFrameIds::kGuideH, _("Add &horizontal guide..."));
  view->Append(MainFrameIds::kViewGuidesClear, _("Clear &guides"));

  wxMenu* layer = new wxMenu;
  layer->Append(MainFrameIds::kLayerAddMask, _("Add layer &mask (white)"));
  layer->Append(MainFrameIds::kLayerInvertMask, _("&Invert layer mask"));
  layer->AppendCheckItem(MainFrameIds::kLayerMaskEnabledMenu, _("&Use layer mask"));

  wxMenu* filt = new wxMenu;
  filt->Append(MainFrameIds::kFilterGauss, _("&Gaussian blur..."));
  filt->Append(MainFrameIds::kFilterMotion, _("&Motion blur..."));
  filt->Append(MainFrameIds::kFilterRadial, _("&Radial blur (approx)..."));
  filt->AppendSeparator();
  filt->Append(MainFrameIds::kFilterUnsharp, _("&Unsharp mask..."));
  filt->Append(MainFrameIds::kFilterEdge, _("&Edge detect"));
  filt->AppendSeparator();
  filt->Append(MainFrameIds::kFilterNoise, _("&Add noise..."));
  filt->Append(MainFrameIds::kFilterReduceNoise, _("&Reduce noise (approx)..."));
  filt->AppendSeparator();
  filt->Append(MainFrameIds::kFilterEmboss, _("&Emboss"));
  filt->Append(MainFrameIds::kFilterOil, _("&Oil paint (approx)..."));

  wxMenu* adj = new wxMenu;
  adj->Append(MainFrameIds::kAdjBC, _("&Brightness / Contrast..."));
  adj->Append(MainFrameIds::kAdjLevels, _("&Levels (simple)..."));
  adj->Append(MainFrameIds::kAdjHueSat, _("&Hue / Saturation..."));
  adj->Append(MainFrameIds::kAdjExposure, _("&Exposure..."));
  adj->Append(MainFrameIds::kAdjCurves, _("Curves (&master)..."));
  adj->Append(MainFrameIds::kAdjColorBalance, _("&Color balance (simple)..."));
  adj->Append(MainFrameIds::kAdjDesat, _("&Desaturate"));

  wxMenu* autoM = new wxMenu;
  autoM->Append(MainFrameIds::kAutoScript, _("&Actions / scripting..."));

  wxMenu* plug = new wxMenu;
  plug->Append(MainFrameIds::kPluginStub, _("&About plugins..."));

  wxMenu* help = new wxMenu;
  help->Append(wxID_ABOUT, _("&About"));

  wxMenuBar* bar = new wxMenuBar;
  bar->Append(file, _("&File"));
  bar->Append(edit, _("&Edit"));
  bar->Append(select, _("&Select"));
  bar->Append(view, _("&View"));
  bar->Append(layer, _("&Layer"));
  bar->Append(image, _("&Image"));
  bar->Append(filt, _("Fi&lters"));
  bar->Append(adj, _("&Adjustments"));
  bar->Append(autoM, _("A&utomate"));
  bar->Append(plug, _("Pl&ugins"));
  bar->Append(help, _("&Help"));
  SetMenuBar(bar);
  Bind(wxEVT_UPDATE_UI, &MainFrame::OnUpdateViewGrid, this, MainFrameIds::kViewGrid);

  wxAcceleratorEntry entries[] = {
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('N'), wxID_NEW),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('O'), wxID_OPEN),
      wxAcceleratorEntry(wxACCEL_CTRL | wxACCEL_SHIFT, static_cast<int>('O'), MainFrameIds::kFileOpenProject),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('S'), wxID_SAVE),
      wxAcceleratorEntry(wxACCEL_CTRL | wxACCEL_SHIFT, static_cast<int>('S'), MainFrameIds::kFileSaveProject),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('Z'), wxID_UNDO),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('Y'), wxID_REDO),
      wxAcceleratorEntry(wxACCEL_CTRL | wxACCEL_SHIFT, static_cast<int>('Z'), wxID_REDO),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('V'), wxID_PASTE),
      wxAcceleratorEntry(wxACCEL_CTRL | wxACCEL_SHIFT, static_cast<int>('C'), MainFrameIds::kEditCopyMerged),
      wxAcceleratorEntry(wxACCEL_CTRL, WXK_ADD, MainFrameIds::kMenuZoomIn),
      wxAcceleratorEntry(wxACCEL_CTRL, WXK_NUMPAD_ADD, MainFrameIds::kMenuZoomIn),
      wxAcceleratorEntry(wxACCEL_CTRL, WXK_SUBTRACT, MainFrameIds::kMenuZoomOut),
      wxAcceleratorEntry(wxACCEL_CTRL, WXK_NUMPAD_SUBTRACT, MainFrameIds::kMenuZoomOut),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('0'), MainFrameIds::kMenuZoomReset),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('B'), ToolToId(ToolId::Brush)),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('V'), ToolToId(ToolId::Move)),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('M'), ToolToId(ToolId::RectSelect)),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('L'), ToolToId(ToolId::EllipseSelect)),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('T'), ToolToId(ToolId::Text)),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('I'), ToolToId(ToolId::Eyedropper)),
      wxAcceleratorEntry(wxACCEL_NORMAL, static_cast<int>('Y'), ToolToId(ToolId::Line)),
      wxAcceleratorEntry(wxACCEL_CTRL, static_cast<int>('T'), MainFrameIds::kTransform),
  };
  wxAcceleratorTable accel(WXSIZEOF(entries), entries);
  SetAcceleratorTable(accel);
}

void MainFrame::BuildToolbar(wxAuiToolBar* tb) {
  tb->SetToolBitmapSize(wxSize(20, 20));
  const auto add = [&](ToolId t, const wxString& tip, wxArtID art) {
    const wxBitmap bmp = ToolBitmapOrPlaceholder(art);
    // GTK+/Unity may mirror toolbar actions with menu entries; an empty label triggers
    // wx assert "non-stock menu item with an empty label".
    tb->AddTool(ToolToId(t), tip, bmp, tip, wxITEM_RADIO);
  };

  add(ToolId::Move, _("Move"), wxART_GO_HOME);
  add(ToolId::RectSelect, _("Rect select"), wxART_LIST);
  add(ToolId::EllipseSelect, _("Ellipse select"), wxART_HELP_SIDE_PANEL);
  add(ToolId::Brush, _("Brush"), wxART_HELP_PAGE);
  add(ToolId::Pencil, _("Pencil"), wxART_EXECUTABLE_FILE);
  add(ToolId::Eraser, _("Eraser"), wxART_DELETE);
  add(ToolId::Eyedropper, _("Eyedropper"), wxART_FIND);
  add(ToolId::Line, _("Line"), wxART_MINUS);
  add(ToolId::Crop, _("Crop"), wxART_CUT);
  add(ToolId::Text, _("Text"), wxART_NORMAL_FILE);
  add(ToolId::Lasso, _("Lasso"), wxART_GO_FORWARD);
  add(ToolId::PolygonLasso, _("Polygon lasso"), wxART_GO_BACK);
  add(ToolId::MagicWand, _("Magic wand"), wxART_REPORT_VIEW);
  add(ToolId::ShapeRect, _("Shape rect"), wxART_LIST);
  add(ToolId::ShapeEllipse, _("Shape ellipse"), wxART_HELP_SIDE_PANEL);
  add(ToolId::CloneStamp, _("Clone stamp"), wxART_COPY);
  add(ToolId::HealingBrush, _("Healing brush"), wxART_PLUS);
  add(ToolId::Smudge, _("Smudge"), wxART_GO_DOWN);
  add(ToolId::BlurTool, _("Blur brush"), wxART_HELP_BOOK);
  add(ToolId::SharpenTool, _("Sharpen brush"), wxART_GO_UP);

  tb->Realize();
  tb->Bind(wxEVT_TOOL, &MainFrame::OnTool, this);
}

void MainFrame::BuildLayout() {
  auto* tb = new wxAuiToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                             wxAUI_TB_DEFAULT_STYLE | wxAUI_TB_VERTICAL);
  BuildToolbar(tb);
  tb->ToggleTool(ToolToId(ToolId::Brush), true);
  tb->Refresh();

  auto* canvasHost = new wxPanel(this);
  constexpr int RULER = 24;
  m_cornerPanel = new wxPanel(canvasHost, wxID_ANY, wxDefaultPosition, wxSize(RULER, RULER));
  m_hRuler = new wxPanel(canvasHost, wxID_ANY);
  m_hRuler->SetMinSize(wxSize(-1, RULER));
  m_vRuler = new wxPanel(canvasHost, wxID_ANY);
  m_vRuler->SetMinSize(wxSize(RULER, -1));
  m_canvas = new CanvasPanel(this, canvasHost, wxID_ANY);
  m_cornerPanel->SetBackgroundColour(wxColour(208, 208, 208));
  m_hRuler->SetBackgroundColour(wxColour(218, 218, 220));
  m_vRuler->SetBackgroundColour(wxColour(218, 218, 220));
  m_cornerPanel->Bind(wxEVT_PAINT, &MainFrame::OnPaintCorner, this);
  m_hRuler->Bind(wxEVT_PAINT, &MainFrame::OnPaintHRuler, this);
  m_vRuler->Bind(wxEVT_PAINT, &MainFrame::OnPaintVRuler, this);

  auto* g = new wxFlexGridSizer(2, 2, 0, 0);
  g->AddGrowableCol(1, 1);
  g->AddGrowableRow(1, 1);
  g->Add(m_cornerPanel, 0, wxEXPAND);
  g->Add(m_hRuler, 0, wxEXPAND);
  g->Add(m_vRuler, 0, wxEXPAND);
  g->Add(m_canvas, 1, wxEXPAND);
  canvasHost->SetSizer(g);

  auto* book = new wxAuiNotebook(this, wxID_ANY, wxDefaultPosition, wxSize(260, 400),
                                 wxAUI_NB_TOP | wxAUI_NB_TAB_SPLIT);

  auto* layersPage = new wxPanel(book);
  auto* lsz = new wxBoxSizer(wxVERTICAL);
  auto* listRow = new wxBoxSizer(wxHORIZONTAL);
  m_layerList = new wxListBox(layersPage, wxID_ANY);
  listRow->Add(m_layerList, 1, wxEXPAND | wxALL, 4);

  auto* bn = new wxButton(layersPage, wxID_ANY, _("New"));
  auto* bd = new wxButton(layersPage, wxID_ANY, _("Del"));
  auto* bdup = new wxButton(layersPage, wxID_ANY, _("Dup"));
  auto* bu = new wxButton(layersPage, wxID_ANY, _("Up"));
  auto* bdn = new wxButton(layersPage, wxID_ANY, _("Dn"));
  bn->Bind(wxEVT_BUTTON, &MainFrame::OnLayerNew, this);
  bd->Bind(wxEVT_BUTTON, &MainFrame::OnLayerDelete, this);
  bdup->Bind(wxEVT_BUTTON, &MainFrame::OnLayerDuplicate, this);
  bu->Bind(wxEVT_BUTTON, &MainFrame::OnLayerUp, this);
  bdn->Bind(wxEVT_BUTTON, &MainFrame::OnLayerDown, this);

  auto* vbtn = new wxBoxSizer(wxVERTICAL);
  const int btnFlags = wxEXPAND | wxBOTTOM;
  vbtn->Add(bn, 0, btnFlags, 2);
  vbtn->Add(bd, 0, btnFlags, 2);
  vbtn->Add(bdup, 0, btnFlags, 2);
  vbtn->Add(bu, 0, btnFlags, 2);
  vbtn->Add(bdn, 0, wxEXPAND);
  listRow->Add(vbtn, 0, wxALIGN_TOP | wxTOP | wxRIGHT | wxBOTTOM, 4);

  lsz->Add(listRow, 1, wxEXPAND);
  layersPage->SetSizer(lsz);
  book->AddPage(layersPage, _("Layers"), true);

  auto* props = new wxPanel(book);
  auto* psz = new wxBoxSizer(wxVERTICAL);
  m_paintMaskCheck = new wxCheckBox(props, wxID_ANY, _("&Paint layer mask (brush tools)"));
  m_layerLockCheck = new wxCheckBox(props, wxID_ANY, _("&Lock layer"));
  m_maskEnabledCheck = new wxCheckBox(props, wxID_ANY, _("&Layer mask enabled"));
  m_paintMaskCheck->Bind(wxEVT_CHECKBOX, &MainFrame::OnPaintMaskCheck, this);
  m_layerLockCheck->Bind(wxEVT_CHECKBOX, &MainFrame::OnLayerLockCheck, this);
  m_maskEnabledCheck->Bind(wxEVT_CHECKBOX, &MainFrame::OnMaskEnabledProp, this);
  psz->Add(m_paintMaskCheck, 0, wxLEFT | wxRIGHT | wxTOP, 4);
  m_layerVisibleCheck = new wxCheckBox(props, wxID_ANY, _("Layer &visible"));
  m_layerVisibleCheck->Bind(wxEVT_CHECKBOX, &MainFrame::OnLayerVisibleCheck, this);
  psz->Add(m_layerVisibleCheck, 0, wxLEFT | wxRIGHT, 4);
  psz->Add(m_layerLockCheck, 0, wxLEFT | wxRIGHT, 4);
  psz->Add(m_maskEnabledCheck, 0, wxLEFT | wxRIGHT, 4);
  psz->Add(new wxStaticText(props, wxID_ANY, _("Brush size")), 0, wxALL, 4);
  m_brushSizeSlider = new wxSlider(props, wxID_ANY, 24, 1, 128, wxDefaultPosition, wxDefaultSize,
                                   wxSL_HORIZONTAL | wxSL_LABELS);
  m_brushSizeSlider->Bind(wxEVT_SLIDER, &MainFrame::OnBrushSizeChange, this);
  psz->Add(m_brushSizeSlider, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  psz->Add(new wxStaticText(props, wxID_ANY, _("Opacity")), 0, wxALL, 4);
  m_opacitySlider = new wxSlider(props, wxID_ANY, 255, 0, 255, wxDefaultPosition, wxDefaultSize,
                                 wxSL_HORIZONTAL | wxSL_LABELS);
  psz->Add(m_opacitySlider, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  psz->Add(new wxStaticText(props, wxID_ANY, _("Blend mode")), 0, wxALL, 4);
  m_blendChoice = new wxChoice(props, wxID_ANY);
  for (int i = 0; i <= static_cast<int>(BlendMode::Subtract); ++i)
    m_blendChoice->Append(BlendModeLabel(static_cast<BlendMode>(i)));
  psz->Add(m_blendChoice, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
  props->SetSizer(psz);
  book->AddPage(props, _("Properties"), false);

  auto* histPage = new wxPanel(book);
  auto* hsz = new wxBoxSizer(wxVERTICAL);
  m_historyList = new wxListBox(histPage, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr,
                                wxLB_SINGLE | wxLB_NEEDED_SB);
  hsz->Add(m_historyList, 1, wxEXPAND | wxALL, 4);
  histPage->SetSizer(hsz);
  book->AddPage(histPage, _("History"), false);

  auto* gradPage = new wxPanel(book);
  auto* gsz = new wxBoxSizer(wxVERTICAL);
  gsz->Add(new wxStaticText(gradPage, wxID_ANY, _("Start colour")), 0, wxALL, 4);
  m_gradStartPicker = new wxColourPickerCtrl(gradPage, wxID_ANY, *wxBLACK);
  gsz->Add(m_gradStartPicker, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  gsz->Add(new wxStaticText(gradPage, wxID_ANY, _("End colour")), 0, wxALL, 4);
  m_gradEndPicker = new wxColourPickerCtrl(gradPage, wxID_ANY, *wxWHITE);
  gsz->Add(m_gradEndPicker, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  gsz->Add(new wxStaticText(gradPage, wxID_ANY, _("Direction")), 0, wxALL, 4);
  m_gradDirChoice = new wxChoice(gradPage, wxID_ANY);
  m_gradDirChoice->Append(_("Horizontal"));
  m_gradDirChoice->Append(_("Vertical"));
  m_gradDirChoice->Append(_("Diagonal"));
  m_gradDirChoice->SetSelection(0);
  gsz->Add(m_gradDirChoice, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  gsz->Add(new wxStaticText(gradPage, wxID_ANY,
                            _("Apply blends the gradient on the active layer. If there is a selection, "
                              "only selected pixels are affected; otherwise the whole layer.")),
           0, wxALL, 4);
  m_gradApplyBtn = new wxButton(gradPage, wxID_ANY, _("&Apply gradient"));
  m_gradApplyBtn->Bind(wxEVT_BUTTON, &MainFrame::OnGradientApply, this);
  gsz->Add(m_gradApplyBtn, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
  gradPage->SetSizer(gsz);
  book->AddPage(gradPage, _("Gradient"), false);

  auto* colourPage = new wxPanel(book);
  auto* csz2 = new wxBoxSizer(wxVERTICAL);
  csz2->Add(new wxStaticText(colourPage, wxID_ANY, _("Foreground")), 0, wxALL, 4);
  m_colourPicker = new wxColourPickerCtrl(colourPage, wxID_ANY);
  csz2->Add(m_colourPicker, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
  csz2->Add(new wxStaticText(colourPage, wxID_ANY, _("Swatches")), 0, wxLEFT | wxRIGHT | wxTOP, 4);
  m_swatchesPanel = new wxPanel(colourPage, wxID_ANY);
  m_swatchesPanel->SetBackgroundColour(wxColour(240, 240, 242));
  m_swatchesPanel->Bind(wxEVT_PAINT, &MainFrame::OnSwatchPaint, this);
  m_swatchesPanel->Bind(wxEVT_LEFT_DOWN, &MainFrame::OnSwatchLeftDown, this);
  UpdateSwatchPanelSize();
  csz2->Add(m_swatchesPanel, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  m_swatchAddBtn = new wxButton(colourPage, wxID_ANY, _("Add &foreground to swatches"));
  m_swatchAddBtn->Bind(wxEVT_BUTTON, &MainFrame::OnSwatchAddClicked, this);
  csz2->Add(m_swatchAddBtn, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
  colourPage->SetSizer(csz2);
  book->AddPage(colourPage, _("Color"), false);

  m_mgr.AddPane(tb, wxAuiPaneInfo()
                      .Name("tools")
                      .Caption(_("Tools"))
                      .Left()
                      .Layer(0)
                      .Row(0)
                      .Floatable(false)
                      .CloseButton(false)
                      .Movable(true)
                      .PinButton(false)
                      .BestSize(wxSize(28, -1))
                      .MinSize(wxSize(24, -1)));
  m_mgr.AddPane(canvasHost, wxAuiPaneInfo().Name("canvas").CenterPane().PaneBorder(false));
  m_mgr.AddPane(book, wxAuiPaneInfo()
                          .Name("panels")
                          .Caption(_("Panels"))
                          .Right()
                          .Layer(0)
                          .BestSize(wxSize(280, 520))
                          .MinSize(wxSize(200, 200)));
  m_mgr.Update();
}

void MainFrame::OnTool(wxCommandEvent& e) {
  const int id = e.GetId();
  if (id < MainFrameIds::kToolFirst || id > MainFrameIds::kToolLast) return;
  ApplyTool(IdToTool(id));
}

void MainFrame::ApplyTool(ToolId t) {
  m_canvas->SetTool(t);
  if (wxWindow* w = m_mgr.GetPane(wxString("tools")).window) {
    if (auto* tb = dynamic_cast<wxAuiToolBar*>(w)) {
      const int tid = ToolToId(t);
      if (tb->FindTool(tid)) tb->ToggleTool(tid, true);
      tb->Refresh();
    }
  }
  SetStatusText(wxString::Format(_("Tool: %s"), ToolLabel(t)));
}

void MainFrame::OnNew(wxCommandEvent&) {
  long w = wxGetNumberFromUser(_("Canvas width in pixels"), _("Width"), _("New document"), 1024, 1,
                               32000, this);
  if (w < 1) return;
  long h = wxGetNumberFromUser(_("Canvas height in pixels"), _("Height"), _("New document"), 768, 1,
                               32000, this);
  if (h < 1) return;
  m_doc.New(static_cast<int>(w), static_cast<int>(h));
  m_canvas->SetDocument(&m_doc);
  m_history.Clear();
  RefreshChrome();
}

void MainFrame::OnOpen(wxCommandEvent&) {
  wxFileDialog dlg(this, _("Open image(s)"), {}, {},
                   _("Images|*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.gif;*.webp|All|*.*"),
                   wxFD_OPEN | wxFD_MULTIPLE | wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() != wxID_OK) return;
  wxArrayString paths;
  dlg.GetPaths(paths);
  OpenPaths(paths);
}

void MainFrame::OpenPaths(const wxArrayString& paths) {
  if (paths.IsEmpty()) return;
  if (paths.GetCount() == 1) {
    wxString p = paths[0];
    if (p.Lower().EndsWith(wxS(".ied"))) {
      wxString err;
      if (!m_doc.LoadProjectFile(p, &err)) {
        wxMessageBox(err, _("Open project"), wxOK | wxICON_ERROR);
        return;
      }
      m_canvas->SetDocument(&m_doc);
      m_canvas->ClearSelection();
      m_history.Clear();
      RefreshChrome();
      return;
    }
  }
  wxString err;
  if (!m_doc.OpenImagePaths(paths, &err)) {
    wxMessageBox(err, _("Open failed"), wxOK | wxICON_ERROR);
    return;
  }
  m_canvas->SetDocument(&m_doc);
  m_history.Clear();
  RefreshChrome();
}

void MainFrame::OnOpenProject(wxCommandEvent&) {
  wxFileDialog dlg(this, _("Open project"), {}, {},
                   _("Image Editor project|*.ied|All files|*.*"),
                   wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() != wxID_OK) return;
  wxArrayString one;
  one.Add(dlg.GetPath());
  OpenPaths(one);
}

void MainFrame::OnSaveProject(wxCommandEvent&) {
  wxFileDialog dlg(this, _("Save project"), {}, {}, _("Image Editor project|*.ied|All files|*.*"),
                   wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dlg.ShowModal() != wxID_OK) return;
  wxString path = dlg.GetPath();
  if (!path.Lower().EndsWith(wxS(".ied"))) path += wxS(".ied");
  wxString err;
  if (!m_doc.SaveProjectFile(path, &err)) {
    wxMessageBox(err, _("Save project"), wxOK | wxICON_ERROR);
    return;
  }
  SetStatusText(_("Project saved"));
}

void MainFrame::OnFileAutosaveInfo(wxCommandEvent&) {
  const wxString path = AutosaveProjectPath();
  wxString msg =
      _("Timed autosave writes the full layered document (IED1) every 3 minutes while the app is open.\n\n");
  msg += _("File: ");
  msg += path;
  msg += wxS("\n\n");
  if (m_lastAutosaveTime.IsValid())
    msg += _("Last autosave: ") + m_lastAutosaveTime.Format(wxS("%Y-%m-%d %H:%M:%S")) + wxS("\n\n");
  else
    msg += _("No autosave has been written yet this session (or the document was empty).\n\n");
  msg += _("Open the autosave file via File → Open Project if you need to recover.");
  wxMessageBox(msg, _("Autosave"), wxOK | wxICON_INFORMATION, this);
}

void MainFrame::OnTabletInfo(wxCommandEvent&) {
  wxMessageBox(_("Tablet pressure and tilt are not implemented; brushes use fixed opacity per stroke."),
               _("Tablet"), wxOK | wxICON_INFORMATION, this);
}

void MainFrame::OnSave(wxCommandEvent&) {
  wxFileDialog dlg(this, _("Export flattened image"), {}, {}, _("PNG|*.png|JPEG|*.jpg;*.jpeg|BMP|*.bmp|TIFF|*.tif;*.tiff|GIF|*.gif"),
                   wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dlg.ShowModal() != wxID_OK) return;
  wxString err;
  if (!m_doc.ExportFlattened(dlg.GetPath(), 90, &err)) {
    wxMessageBox(err, _("Export failed"), wxOK | wxICON_ERROR);
    return;
  }
  SetStatusText(_("Exported"));
}

void MainFrame::OnExit(wxCommandEvent&) { Close(true); }

void MainFrame::OnUndo(wxCommandEvent&) {
  if (!m_history.CanUndo()) return;
  m_history.Undo(m_doc);
  RefreshChrome();
}

void MainFrame::OnRedo(wxCommandEvent&) {
  if (!m_history.CanRedo()) return;
  m_history.Redo(m_doc);
  RefreshChrome();
}

void MainFrame::OnPaste(wxCommandEvent&) {
  if (!wxTheClipboard->Open()) return;
  if (!wxTheClipboard->IsSupported(wxDF_BITMAP)) {
    wxTheClipboard->Close();
    return;
  }
  wxBitmapDataObject data;
  if (!wxTheClipboard->GetData(data)) {
    wxTheClipboard->Close();
    return;
  }
  wxTheClipboard->Close();
  wxBitmap bmp = data.GetBitmap();
  if (!bmp.IsOk()) return;
  wxImage img = bmp.ConvertToImage();
  if (!img.HasAlpha()) img.InitAlpha();
  if (m_doc.Width() <= 0) m_doc.New(img.GetWidth(), img.GetHeight());
  m_doc.AddLayer(_("Pasted"));
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  const int lw = std::min(img.GetWidth(), m_doc.Width());
  const int lh = std::min(img.GetHeight(), m_doc.Height());
  for (int y = 0; y < lh; ++y) {
    for (int x = 0; x < lw; ++x) {
      L->Image().SetRGB(x, y, img.GetRed(x, y), img.GetGreen(x, y), img.GetBlue(x, y));
      L->Image().SetAlpha(x, y, img.HasAlpha() ? img.GetAlpha(x, y) : 255);
    }
  }
  RefreshChrome();
}

void MainFrame::OnCopyMerged(wxCommandEvent&) {
  if (m_doc.Width() <= 0 || m_doc.Height() <= 0) return;
  wxImage flat = m_doc.CompositeImage();
  if (!flat.IsOk()) return;
  wxBitmap bmp(flat);
  if (!bmp.IsOk()) return;
  if (!wxTheClipboard->Open()) return;
  wxTheClipboard->SetData(new wxBitmapDataObject(bmp));
  wxTheClipboard->Flush();
  wxTheClipboard->Close();
  SetStatusText(_("Copied merged image to clipboard"));
}

void MainFrame::OnAbout(wxCommandEvent&) {
  wxAboutDialogInfo info;
  info.SetName(_("Image Editor"));
  info.SetVersion(_("0.1"));
  info.SetDescription(_("wxWidgets layered raster editor scaffold (PRD-driven)."));
  info.SetWebSite("https://wxwidgets.org", _("wxWidgets"));
  wxAboutBox(info, this);
}

void MainFrame::OnZoomIn(wxCommandEvent&) {
  m_canvas->SetZoom(m_canvas->GetZoom() * 1.15);
}

void MainFrame::OnZoomOut(wxCommandEvent&) {
  m_canvas->SetZoom(m_canvas->GetZoom() / 1.15);
}

void MainFrame::OnZoomReset(wxCommandEvent&) { m_canvas->SetZoom(1.0); }

void MainFrame::CommitLayerEdit(int layerIndex, const wxImage& before, wxString desc) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(layerIndex));
  if (!L) return;
  wxImage after = L->CloneImage();
  if (ImagesEqual(before, after)) return;
  m_history.PushApplied(
      MakeLayerImageCommand(layerIndex, before.Copy(), std::move(after), std::move(desc)));
}

void MainFrame::CommitMaskEdit(int layerIndex, const wxImage& before, wxString desc) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(layerIndex));
  if (!L || !L->HasMask()) return;
  wxImage after = L->Mask().Copy();
  if (ImagesEqual(before, after)) return;
  m_history.PushApplied(
      MakeLayerMaskCommand(layerIndex, before.Copy(), std::move(after), std::move(desc)));
}

void MainFrame::ApplyRasterFilter(const wxString& name, const std::function<void(wxImage&)>& op) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  wxImage before = L->CloneImage();
  wxImage work = before.Copy();
  op(work);
  if (ImagesEqual(before, work)) return;
  L->Image() = work;
  m_history.PushApplied(MakeLayerImageCommand(m_doc.ActiveLayerIndex(), before, std::move(work), name));
  RefreshChrome();
}

void MainFrame::SetColourFromCanvas(const wxColour& c) {
  m_colourPicker->SetColour(c);
  m_canvas->SetForeground(c);
}

void MainFrame::RefreshChrome() {
  m_canvas->RefreshCanvas();
  UpdateLayerList();
  UpdateHistoryList();
  SyncChromeFromLayer();
}

void MainFrame::SetStatusDocPoint(const wxPoint& docPt) {
  if (!m_doc.Width()) {
    SetStatusText(wxString(), 1);
    return;
  }
  SetStatusText(wxString::Format(_("X: %d  Y: %d"), docPt.x, docPt.y), 1);
}

void MainFrame::ClearDocStatus() { SetStatusText(wxString(), 1); }

void MainFrame::RefreshRulers() {
  if (m_hRuler) m_hRuler->Refresh();
  if (m_vRuler) m_vRuler->Refresh();
}

void MainFrame::ShowToolStub(const wxString& featureName) {
  SetStatusText(featureName + _(" — not yet implemented in this build."));
}

void MainFrame::OnCropMenu(wxCommandEvent&) { OnCropRequested(); }

void MainFrame::OnCropRequested() {
  if (!m_canvas->HasSelection()) {
    SetStatusText(_("Create a selection first (marquee, lasso, polygon, or magic wand)."));
    return;
  }
  m_doc.CropToRect(m_canvas->SelectionInDoc());
  m_canvas->ClearSelection();
  m_history.Clear();
  RefreshChrome();
}

void MainFrame::OnSelectClear(wxCommandEvent&) {
  m_canvas->ClearSelection();
  RefreshChrome();
}

void MainFrame::OnSelectCombineMode(wxCommandEvent& e) {
  const int off = e.GetId() - MainFrameIds::kSelCombineFirst;
  if (off < 0 || off > 3) return;
  m_doc.SetSelectionCombineMode(static_cast<SelectionCombineMode>(off));
}

void MainFrame::OnSelectFeather(wxCommandEvent&) {
  long px = wxGetNumberFromUser(_("Pixels (applied when creating or modifying selection)"), _("Feather"),
                                _("Selection feather"), m_doc.GetSelectionFeatherPx(), 0, 128, this);
  if (px < 0) return;
  m_doc.SetSelectionFeatherPx(static_cast<int>(px));
}

void MainFrame::OnUpdateSelectCombine(wxUpdateUIEvent& e) {
  const int off = e.GetId() - MainFrameIds::kSelCombineFirst;
  if (off < 0 || off > 3) return;
  e.Check(static_cast<int>(m_doc.GetSelectionCombineMode()) == off);
}

void MainFrame::OnViewGrid(wxCommandEvent& e) {
  m_doc.SetShowGrid(e.IsChecked());
  m_canvas->Refresh();
}

void MainFrame::OnUpdateViewGrid(wxUpdateUIEvent& e) { e.Check(m_doc.ShowGrid()); }

void MainFrame::OnViewGuidesClear(wxCommandEvent&) {
  m_doc.ClearGuides();
  m_canvas->Refresh();
}

void MainFrame::OnLayerAddMask(wxCommandEvent&) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  L->CreateMaskWhite();
  L->SetMaskEnabled(true);
  RefreshChrome();
}

void MainFrame::OnFilterGaussian(wxCommandEvent&) {
  long r = wxGetNumberFromUser(_("Radius in pixels"), _("Radius"), _("Gaussian blur"), 2, 0, 64, this);
  if (r < 0) return;
  ApplyRasterFilter(_("Gaussian blur"), [r](wxImage& img) { PixOps::GaussianBlur(img, static_cast<int>(r)); });
}

void MainFrame::OnFilterUnsharp(wxCommandEvent&) {
  long rad = wxGetNumberFromUser(_("Radius"), _("Radius"), _("Unsharp mask"), 1, 0, 32, this);
  if (rad < 0) return;
  ApplyRasterFilter(_("Unsharp mask"), [rad](wxImage& img) {
    PixOps::UnsharpMask(img, static_cast<int>(rad), 1.f, 0.f);
  });
}

void MainFrame::OnFilterEdge(wxCommandEvent&) {
  ApplyRasterFilter(_("Edge detect"), [](wxImage& img) { PixOps::EdgeDetect(img); });
}

void MainFrame::OnAdjBrightnessContrast(wxCommandEvent&) {
  long b = wxGetNumberFromUser(_("Brightness (-100 to 100)"), _("Brightness"), _("Adjustments"), 0, -100, 100,
                                 this);
  if (b < -100) return;
  long c = wxGetNumberFromUser(_("Contrast (-100 to 100)"), _("Contrast"), _("Adjustments"), 0, -100, 100,
                                 this);
  if (c < -100) return;
  ApplyRasterFilter(_("Brightness / contrast"), [b, c](wxImage& img) {
    PixOps::ApplyBrightnessContrast(img, static_cast<float>(b) / 100.f, static_cast<float>(c) / 100.f);
  });
}

void MainFrame::OnAdjDesaturate(wxCommandEvent&) {
  ApplyRasterFilter(_("Desaturate"), [](wxImage& img) { PixOps::Desaturate(img); });
}

void MainFrame::OnEyedropperMode(wxCommandEvent& e) {
  const int off = e.GetId() - MainFrameIds::kEditEyeFirst;
  if (off < 0 || off > 2) return;
  m_canvas->SetEyedropperMode(static_cast<EyedropperSampleMode>(off));
}

void MainFrame::OnUpdateEyedropperMode(wxUpdateUIEvent& e) {
  e.Check(static_cast<int>(m_canvas->GetEyedropperMode()) == (e.GetId() - MainFrameIds::kEditEyeFirst));
}

void MainFrame::OnHistorySnapshot(wxCommandEvent&) {
  wxDialog dlg(this, wxID_ANY, _("Document snapshots"));
  auto* root = new wxBoxSizer(wxVERTICAL);
  auto* lb =
      new wxListBox(&dlg, wxID_ANY, wxDefaultPosition, wxSize(400, 260), 0, nullptr, wxLB_SINGLE);
  const auto refill = [&]() {
    lb->Clear();
    for (const auto& s : m_documentSnapshots) lb->Append(s.first);
  };
  refill();
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  auto* bn = new wxButton(&dlg, wxID_ANY, _("&New..."));
  auto* br = new wxButton(&dlg, wxID_ANY, _("&Restore"));
  auto* bd = new wxButton(&dlg, wxID_ANY, _("&Delete"));
  auto* bc = new wxButton(&dlg, wxID_CANCEL, _("Close"));
  row->Add(bn, 0, wxRIGHT, 4);
  row->Add(br, 0, wxRIGHT, 4);
  row->Add(bd, 0, wxRIGHT, 4);
  row->AddStretchSpacer(1);
  row->Add(bc, 0);
  root->Add(lb, 1, wxEXPAND | wxALL, 8);
  root->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
  dlg.SetSizerAndFit(root);

  bn->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    wxTextEntryDialog nameDlg(
        &dlg, _("Snapshot name"), _("New snapshot"),
        wxString::Format(_("Snapshot %u"), static_cast<unsigned>(m_documentSnapshots.size() + 1)));
    if (nameDlg.ShowModal() != wxID_OK) return;
    std::vector<unsigned char> blob;
    wxString err;
    if (!m_doc.SaveProjectToMemory(blob, &err)) {
      wxMessageBox(err, _("Snapshot"), wxOK | wxICON_ERROR, &dlg);
      return;
    }
    if (m_documentSnapshots.size() >= kMaxDocSnapshots) m_documentSnapshots.pop_back();
    m_documentSnapshots.insert(m_documentSnapshots.begin(),
                               std::make_pair(nameDlg.GetValue(), std::move(blob)));
    refill();
  });
  br->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    const int i = lb->GetSelection();
    if (i == wxNOT_FOUND) return;
    if (wxMessageBox(_("Replace the current document with this snapshot? Undo history will be cleared."),
                     _("Restore snapshot"), wxYES_NO | wxICON_QUESTION, &dlg) != wxYES)
      return;
    const auto& blob = m_documentSnapshots[static_cast<size_t>(i)].second;
    wxString err;
    if (!m_doc.LoadProjectFromMemory(blob.data(), blob.size(), &err)) {
      wxMessageBox(err, _("Restore snapshot"), wxOK | wxICON_ERROR, &dlg);
      return;
    }
    m_canvas->SetDocument(&m_doc);
    m_canvas->ClearSelection();
    m_history.Clear();
    RefreshChrome();
    dlg.EndModal(wxID_OK);
  });
  bd->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    const int i = lb->GetSelection();
    if (i == wxNOT_FOUND) return;
    m_documentSnapshots.erase(m_documentSnapshots.begin() + i);
    refill();
  });
  bc->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { dlg.EndModal(wxID_CANCEL); });
  dlg.ShowModal();
}

void MainFrame::OnSelectWandTolerance(wxCommandEvent&) {
  long t = wxGetNumberFromUser(_("Color distance tolerance (0–255)"), _("Tolerance"),
                               _("Magic wand / Quick select"), m_doc.GetWandTolerance(), 0, 255, this);
  if (t < 0) return;
  m_doc.SetWandTolerance(static_cast<int>(t));
}

void MainFrame::OnViewRulers(wxCommandEvent& e) {
  m_doc.SetShowRulers(e.IsChecked());
  RefreshRulers();
}

void MainFrame::OnUpdateViewRulers(wxUpdateUIEvent& e) { e.Check(m_doc.ShowRulers()); }

void MainFrame::OnViewSnapGrid(wxCommandEvent& e) { m_doc.SetSnapToGrid(e.IsChecked()); }

void MainFrame::OnUpdateViewSnapGrid(wxUpdateUIEvent& e) { e.Check(m_doc.SnapToGrid()); }

void MainFrame::OnViewSnapGuides(wxCommandEvent& e) { m_doc.SetSnapToGuides(e.IsChecked()); }

void MainFrame::OnUpdateViewSnapGuides(wxUpdateUIEvent& e) { e.Check(m_doc.SnapToGuides()); }

void MainFrame::OnViewGridSpacing(wxCommandEvent&) {
  long sp = wxGetNumberFromUser(_("Pixels between grid lines"), _("Spacing"), _("Grid spacing"),
                                m_doc.GridSpacing(), 2, 512, this);
  if (sp < 2) return;
  m_doc.SetGridSpacing(static_cast<int>(sp));
  m_canvas->Refresh();
}

void MainFrame::OnGuideVertical(wxCommandEvent&) {
  long x = wxGetNumberFromUser(_("X position in document pixels"), _("X"), _("Vertical guide"), 0, 0,
                                m_doc.Width() - 1, this);
  if (x < 0) return;
  m_doc.AddVerticalGuide(static_cast<int>(x));
  m_canvas->Refresh();
}

void MainFrame::OnGuideHorizontal(wxCommandEvent&) {
  long y = wxGetNumberFromUser(_("Y position in document pixels"), _("Y"), _("Horizontal guide"), 0, 0,
                                m_doc.Height() - 1, this);
  if (y < 0) return;
  m_doc.AddHorizontalGuide(static_cast<int>(y));
  m_canvas->Refresh();
}

void MainFrame::OnLayerInvertMask(wxCommandEvent&) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L || !L->HasMask()) return;
  wxImage before = L->Mask().Copy();
  L->InvertMask();
  CommitMaskEdit(m_doc.ActiveLayerIndex(), before, _("Invert mask"));
  RefreshChrome();
}

void MainFrame::OnLayerMaskToggleMenu(wxCommandEvent& e) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L || !L->HasMask()) return;
  L->SetMaskEnabled(e.IsChecked());
  m_canvas->MarkCompositeDirty();
  m_suppressChrome = true;
  if (m_maskEnabledCheck) m_maskEnabledCheck->SetValue(e.IsChecked());
  m_suppressChrome = false;
  RefreshChrome();
}

void MainFrame::OnUpdateLayerMaskMenu(wxUpdateUIEvent& e) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  e.Enable(L != nullptr && L->HasMask());
  if (L && L->HasMask()) e.Check(L->MaskEnabled());
}

void MainFrame::OnTransformDialog(wxCommandEvent&) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L || L->Locked()) return;
  long sc = wxGetNumberFromUser(_("Percent of original size"), _("Scale %"), _("Transform layer"), 100, 1,
                                  800, this);
  if (sc < 1) return;
  long rot = wxGetNumberFromUser(_("Degrees counter-clockwise"), _("Rotate °"), _("Transform layer"), 0, -360,
                                   360, this);
  if (rot < -360) return;
  wxImage before = L->CloneImage();
  wxImage tr = ScaleAndRotateImage(before, static_cast<double>(sc), static_cast<double>(rot));
  if (!tr.IsOk()) return;
  wxImage out = PasteCenteredOnCanvas(tr, m_doc.Width(), m_doc.Height());
  if (!out.IsOk()) return;
  L->Image() = out;
  wxImage after = L->CloneImage();
  m_history.PushApplied(
      MakeLayerImageCommand(m_doc.ActiveLayerIndex(), before, std::move(after), _("Transform")));
  RefreshChrome();
}

void MainFrame::OnFilterMotion(wxCommandEvent&) {
  long len = wxGetNumberFromUser(_("Length in pixels"), _("Length"), _("Motion blur"), 8, 1, 64, this);
  if (len < 1) return;
  long ang = wxGetNumberFromUser(_("Angle in degrees"), _("Angle"), _("Motion blur"), 0, -180, 180, this);
  if (ang < -180) return;
  ApplyRasterFilter(_("Motion blur"), [len, ang](wxImage& img) {
    PixOps::MotionBlur(img, static_cast<int>(len), static_cast<float>(ang));
  });
}

void MainFrame::OnFilterRadial(wxCommandEvent&) {
  long s = wxGetNumberFromUser(_("Strength (1–30)"), _("Strength"), _("Radial blur"), 6, 1, 30, this);
  if (s < 1) return;
  ApplyRasterFilter(_("Radial blur"), [s](wxImage& img) { PixOps::RadialBlurApprox(img, static_cast<int>(s)); });
}

void MainFrame::OnFilterNoise(wxCommandEvent&) {
  long a = wxGetNumberFromUser(_("Amount ×100 (e.g. 15 = 0.15)"), _("Amount"), _("Add noise"), 15, 0, 100,
                                 this);
  if (a < 0) return;
  ApplyRasterFilter(_("Add noise"), [a](wxImage& img) { PixOps::AddNoise(img, static_cast<float>(a) / 100.f); });
}

void MainFrame::OnFilterReduceNoise(wxCommandEvent&) {
  long r = wxGetNumberFromUser(_("Radius"), _("Radius"), _("Reduce noise"), 1, 0, 8, this);
  if (r < 0) return;
  ApplyRasterFilter(_("Reduce noise"), [r](wxImage& img) { PixOps::ReduceNoiseApprox(img, static_cast<int>(r)); });
}

void MainFrame::OnFilterEmboss(wxCommandEvent&) {
  ApplyRasterFilter(_("Emboss"), [](wxImage& img) { PixOps::Emboss(img); });
}

void MainFrame::OnFilterOil(wxCommandEvent&) {
  long rad = wxGetNumberFromUser(_("Radius (1–8)"), _("Radius"), _("Oil paint"), 3, 1, 8, this);
  if (rad < 1) return;
  ApplyRasterFilter(_("Oil paint"), [rad](wxImage& img) { PixOps::OilPaintApprox(img, static_cast<int>(rad)); });
}

void MainFrame::OnAdjLevels(wxCommandEvent&) {
  long ib = wxGetNumberFromUser(_("Input black (0–255)"), _("In black"), _("Levels"), 0, 0, 254, this);
  if (ib < 0) return;
  long iw = wxGetNumberFromUser(_("Input white (1–255)"), _("In white"), _("Levels"), 255, 1, 255, this);
  if (iw < 1) return;
  long gamma = wxGetNumberFromUser(_("Gamma ×100 (100 = 1.0)"), _("Gamma"), _("Levels"), 100, 20, 500, this);
  if (gamma < 20) return;
  long ob = wxGetNumberFromUser(_("Output black (0–255)"), _("Out black"), _("Levels"), 0, 0, 255, this);
  if (ob < 0) return;
  long ow = wxGetNumberFromUser(_("Output white (0–255)"), _("Out white"), _("Levels"), 255, 0, 255, this);
  if (ow < 0) return;
  ApplyRasterFilter(_("Levels"), [ib, iw, gamma, ob, ow](wxImage& img) {
    PixOps::ApplyLevels(img, static_cast<float>(ib) / 255.f, static_cast<float>(iw) / 255.f,
                        static_cast<float>(gamma) / 100.f, static_cast<float>(ob) / 255.f,
                        static_cast<float>(ow) / 255.f);
  });
}

void MainFrame::OnAdjHueSat(wxCommandEvent&) {
  long h = wxGetNumberFromUser(_("Hue shift in degrees (-180–180)"), _("Hue"), _("Hue / Saturation"), 0, -180,
                                 180, this);
  if (h < -180) return;
  long s = wxGetNumberFromUser(_("Saturation ×100 (100 = unchanged)"), _("Saturation"), _("Hue / Saturation"),
                                 100, 0, 300, this);
  if (s < 0) return;
  long li = wxGetNumberFromUser(_("Lightness ×100 (100 = unchanged)"), _("Lightness"), _("Hue / Saturation"), 100,
                                  0, 300, this);
  if (li < 0) return;
  ApplyRasterFilter(_("Hue / saturation"), [h, s, li](wxImage& img) {
    PixOps::ApplyHueSaturation(img, static_cast<float>(h), static_cast<float>(s) / 100.f,
                               static_cast<float>(li) / 100.f);
  });
}

void MainFrame::OnAdjExposure(wxCommandEvent&) {
  long t = wxGetNumberFromUser(_("Stops ×100 (0 = none, 100 = +1 stop)"), _("Exposure"), _("Exposure"), 0, -400,
                                 400, this);
  if (t < -400) return;
  ApplyRasterFilter(_("Exposure"), [t](wxImage& img) { PixOps::ApplyExposure(img, static_cast<float>(t) / 100.f); });
}

void MainFrame::OnAdjCurves(wxCommandEvent&) {
  long o64 = wxGetNumberFromUser(_("Output level at input 64 (shadows; default 64)"), _("Out @64"),
                                 _("Curves (master)"), 64, 0, 255, this);
  if (o64 < 0) return;
  long o128 = wxGetNumberFromUser(_("Output level at input 128 (midtones; default 128)"), _("Out @128"),
                                  _("Curves (master)"), 128, 0, 255, this);
  if (o128 < 0) return;
  long o192 = wxGetNumberFromUser(_("Output level at input 192 (highlights; default 192)"), _("Out @192"),
                                  _("Curves (master)"), 192, 0, 255, this);
  if (o192 < 0) return;
  std::array<unsigned char, 256> lut{};
  PixOps::BuildToneCurveLut(static_cast<int>(o64), static_cast<int>(o128), static_cast<int>(o192), lut.data());
  ApplyRasterFilter(_("Curves (master)"), [lut](wxImage& img) { PixOps::ApplyRgbMasterLut(img, lut.data()); });
}

void MainFrame::OnAdjColorBalance(wxCommandEvent&) {
  long dr = wxGetNumberFromUser(_("Red bias (−100 to +100)"), _("Red"), _("Color balance"), 0, -100, 100, this);
  if (dr < -100) return;
  long dg = wxGetNumberFromUser(_("Green bias (−100 to +100)"), _("Green"), _("Color balance"), 0, -100, 100,
                                  this);
  if (dg < -100) return;
  long db = wxGetNumberFromUser(_("Blue bias (−100 to +100)"), _("Blue"), _("Color balance"), 0, -100, 100,
                                  this);
  if (db < -100) return;
  ApplyRasterFilter(_("Color balance"), [dr, dg, db](wxImage& img) {
    PixOps::ApplyRgbBias(img, static_cast<int>(dr), static_cast<int>(dg), static_cast<int>(db));
  });
}

void MainFrame::OnGradientApply(wxCommandEvent&) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L || L->Locked()) return;
  if (!m_gradStartPicker || !m_gradEndPicker || !m_gradDirChoice) return;
  int dir = m_gradDirChoice->GetSelection();
  if (dir < 0 || dir > 2) dir = 0;
  const wxColour c0 = m_gradStartPicker->GetColour();
  const wxColour c1 = m_gradEndPicker->GetColour();
  wxImage before = L->CloneImage();
  wxImage work = before.Copy();
  const wxImage* maskPtr = nullptr;
  if (m_doc.HasSelectionMask()) maskPtr = &m_doc.SelectionMask();
  PixOps::ApplyLinearGradient(work, c0, c1, dir, maskPtr);
  if (ImagesEqual(before, work)) return;
  L->Image() = std::move(work);
  m_history.PushApplied(
      MakeLayerImageCommand(m_doc.ActiveLayerIndex(), std::move(before), L->CloneImage(), _("Linear gradient")));
  RefreshChrome();
}

void MainFrame::OnFileDocInfo(wxCommandEvent&) {
  wxTextEntryDialog a(this, _("Author"), _("Document metadata"), m_doc.Author());
  if (a.ShowModal() != wxID_OK) return;
  wxTextEntryDialog d(this, _("Description"), _("Document metadata"), m_doc.Description(),
                      wxOK | wxCANCEL | wxCENTRE | wxTE_MULTILINE);
  if (d.ShowModal() != wxID_OK) return;
  m_doc.SetAuthor(a.GetValue());
  m_doc.SetDescription(d.GetValue());
  SetStatusText(_("Metadata updated"));
}

void MainFrame::OnFileBatchExport(wxCommandEvent&) {
  wxDirDialog inDlg(this, _("Choose folder of images to convert"), {}, wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
  if (inDlg.ShowModal() != wxID_OK) return;
  wxDirDialog outDlg(this, _("Choose output folder"), {}, wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
  if (outDlg.ShowModal() != wxID_OK) return;
  const wxString choices[] = {_("PNG"), _("JPEG"), _("BMP"), _("TIFF"), _("GIF")};
  wxSingleChoiceDialog fmtDlg(this, _("Choose output format for all converted files:"), _("Batch export"),
                              WXSIZEOF(choices), choices);
  if (fmtDlg.ShowModal() != wxID_OK) return;
  const int ch = fmtDlg.GetSelection();
  if (ch < 0 || ch > 4) return;
  static const wxBitmapType kTypes[] = {wxBITMAP_TYPE_PNG, wxBITMAP_TYPE_JPEG, wxBITMAP_TYPE_BMP,
                                        wxBITMAP_TYPE_TIFF, wxBITMAP_TYPE_GIF};
  static const char* kExt[] = {"png", "jpg", "bmp", "tif", "gif"};
  const wxBitmapType outType = kTypes[ch];
  wxArrayString files;
  wxDir::GetAllFiles(inDlg.GetPath(), &files, wxEmptyString, wxDIR_FILES);
  int ok = 0;
  for (size_t i = 0; i < files.GetCount(); ++i) {
    wxImage img;
    if (!img.LoadFile(files[i])) continue;
    wxImage toSave = img;
    if (outType == wxBITMAP_TYPE_JPEG && toSave.HasAlpha()) toSave = FlattenAlphaOnWhite(toSave);
    if (outType == wxBITMAP_TYPE_JPEG) toSave.SetOption(wxIMAGE_OPTION_QUALITY, 90);
    wxFileName fn(files[i]);
    fn.SetPath(outDlg.GetPath());
    fn.SetExt(kExt[ch]);
    if (toSave.SaveFile(fn.GetFullPath(), outType)) ++ok;
  }
  wxMessageBox(wxString::Format(_("Exported %d of %u files (%s)."), ok,
                                static_cast<unsigned>(files.GetCount()), choices[ch]),
               _("Batch export"), wxOK | wxICON_INFORMATION, this);
}

void MainFrame::OnAutomationScript(wxCommandEvent&) {
  wxMessageBox(_("Action recording and scripting are not implemented in this build."), _("Automate"),
               wxOK | wxICON_INFORMATION, this);
}

void MainFrame::OnPluginStub(wxCommandEvent&) {
  wxMessageBox(_("Plugins: filter/format/tool extensions via shared libraries are not wired yet."), _("Plugins"),
               wxOK | wxICON_INFORMATION, this);
}

void MainFrame::OnAutosaveTimer(wxTimerEvent&) {
  if (m_doc.Width() <= 0 || m_doc.LayerCount() == 0) return;
  const wxString path = AutosaveProjectPath();
  wxFileName out(path);
  const wxString dirPath = out.GetPath();
  if (!wxFileName::DirExists(dirPath))
    wxFileName::Mkdir(dirPath, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  wxString err;
  if (m_doc.SaveProjectFile(path, &err))
    m_lastAutosaveTime = wxDateTime::Now();
}

void MainFrame::InitDefaultSwatches() {
  m_swatches = {wxColour(0, 0, 0),       wxColour(64, 64, 64),     wxColour(128, 128, 128),
                wxColour(192, 192, 192),   wxColour(255, 255, 255),   wxColour(255, 0, 0),
                wxColour(0, 255, 0),       wxColour(0, 0, 255),       wxColour(255, 255, 0),
                wxColour(255, 0, 255),     wxColour(0, 255, 255),     wxColour(128, 64, 0),
                wxColour(255, 128, 64),    wxColour(64, 128, 255),    wxColour(200, 180, 140),
                wxColour(40, 80, 40),      wxColour(80, 40, 120),     wxColour(200, 60, 80)};
}

void MainFrame::UpdateSwatchPanelSize() {
  if (!m_swatchesPanel) return;
  m_swatchesPanel->SetMinSize(wxSize(200, SwatchGridHeightPx(m_swatches.size())));
  m_swatchesPanel->Refresh();
}

void MainFrame::OnSwatchPaint(wxPaintEvent&) {
  if (!m_swatchesPanel) return;
  wxPaintDC dc(m_swatchesPanel);
  dc.SetPen(wxPen(wxColour(160, 160, 165)));
  constexpr int cols = 6;
  constexpr int cell = 22;
  constexpr int gap = 2;
  const wxSize sz = m_swatchesPanel->GetClientSize();
  dc.SetBrush(wxBrush(m_swatchesPanel->GetBackgroundColour()));
  dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());
  for (size_t i = 0; i < m_swatches.size(); ++i) {
    const int col = static_cast<int>(i % cols);
    const int row = static_cast<int>(i / cols);
    const int x = 4 + col * (cell + gap);
    const int y = 4 + row * (cell + gap);
    dc.SetBrush(wxBrush(m_swatches[i]));
    dc.DrawRectangle(x, y, cell, cell);
  }
}

void MainFrame::OnSwatchLeftDown(wxMouseEvent& e) {
  constexpr int cols = 6;
  constexpr int cell = 22;
  constexpr int gap = 2;
  const wxPoint p = e.GetPosition();
  const int col = (p.x - 4) / (cell + gap);
  const int row = (p.y - 4) / (cell + gap);
  if (col < 0 || col >= cols || row < 0) return;
  const size_t idx = static_cast<size_t>(row * cols + col);
  if (idx >= m_swatches.size()) return;
  const wxColour c = m_swatches[idx];
  m_suppressChrome = true;
  if (m_colourPicker) m_colourPicker->SetColour(c);
  m_suppressChrome = false;
  if (m_canvas) m_canvas->SetForeground(c);
}

void MainFrame::OnSwatchAddClicked(wxCommandEvent&) {
  if (!m_colourPicker) return;
  constexpr size_t kMaxSwatches = 48;
  if (m_swatches.size() >= kMaxSwatches) m_swatches.erase(m_swatches.begin());
  m_swatches.push_back(m_colourPicker->GetColour());
  UpdateSwatchPanelSize();
  if (m_swatchesPanel) m_swatchesPanel->Refresh();
}

void MainFrame::OnPaintCorner(wxPaintEvent&) {
  wxPaintDC dc(m_cornerPanel);
  dc.SetBrush(wxBrush(wxColour(208, 208, 208)));
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.DrawRectangle(0, 0, m_cornerPanel->GetClientSize().GetWidth(),
                   m_cornerPanel->GetClientSize().GetHeight());
}

void MainFrame::OnPaintHRuler(wxPaintEvent&) {
  wxPaintDC dc(m_hRuler);
  const int cw = m_hRuler->GetClientSize().GetWidth();
  const int ch = m_hRuler->GetClientSize().GetHeight();
  dc.SetBrush(wxBrush(wxColour(218, 218, 220)));
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.DrawRectangle(0, 0, cw, ch);
  if (!m_doc.ShowRulers() || !m_canvas || m_doc.Width() <= 0) return;
  int vx = 0;
  int vy = 0;
  m_canvas->GetViewStart(&vx, &vy);
  const int scrollPx = vx * 16;
  const double z = m_canvas->GetZoom();
  dc.SetPen(wxPen(wxColour(90, 90, 95), 1));
  dc.SetTextForeground(wxColour(45, 45, 50));
  for (int docX = 0; docX <= m_doc.Width(); docX += 10) {
    const int sx = static_cast<int>(docX * z - scrollPx + 0.5);
    if (sx < -2 || sx > cw + 2) continue;
    const int tick = (docX % 100 == 0) ? ch - 1 : ch - 6;
    dc.DrawLine(sx, ch - 1, sx, tick);
    if (docX % 100 == 0 && docX >= 0)
      dc.DrawText(wxString::Format("%d", docX), sx + 2, 2);
  }
}

void MainFrame::OnPaintVRuler(wxPaintEvent&) {
  wxPaintDC dc(m_vRuler);
  const int cw = m_vRuler->GetClientSize().GetWidth();
  const int ch = m_vRuler->GetClientSize().GetHeight();
  dc.SetBrush(wxBrush(wxColour(218, 218, 220)));
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.DrawRectangle(0, 0, cw, ch);
  if (!m_doc.ShowRulers() || !m_canvas || m_doc.Height() <= 0) return;
  int vx = 0;
  int vy = 0;
  m_canvas->GetViewStart(&vx, &vy);
  const int scrollPy = vy * 16;
  const double z = m_canvas->GetZoom();
  dc.SetPen(wxPen(wxColour(90, 90, 95), 1));
  dc.SetTextForeground(wxColour(45, 45, 50));
  for (int docY = 0; docY <= m_doc.Height(); docY += 10) {
    const int sy = static_cast<int>(docY * z - scrollPy + 0.5);
    if (sy < -2 || sy > ch + 2) continue;
    const int tick = (docY % 100 == 0) ? cw - 1 : cw - 6;
    dc.DrawLine(cw - 1, sy, tick, sy);
    if (docY % 100 == 0 && docY >= 0)
      dc.DrawText(wxString::Format("%d", docY), 2, sy + 2);
  }
}

void MainFrame::OnPaintMaskCheck(wxCommandEvent& e) {
  if (m_suppressChrome) return;
  m_canvas->SetPaintTargetMask(e.IsChecked());
}

void MainFrame::OnLayerLockCheck(wxCommandEvent& e) {
  if (m_suppressChrome) return;
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (L) L->SetLocked(e.IsChecked());
}

void MainFrame::OnMaskEnabledProp(wxCommandEvent& e) {
  if (m_suppressChrome) return;
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L || !L->HasMask()) return;
  L->SetMaskEnabled(e.IsChecked());
  m_canvas->MarkCompositeDirty();
  RefreshChrome();
}

void MainFrame::OnLayerVisibleCheck(wxCommandEvent& e) {
  if (m_suppressChrome) return;
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  L->SetVisible(e.IsChecked());
  m_canvas->MarkCompositeDirty();
  m_canvas->Refresh();
  UpdateLayerList();
  m_suppressLayerEvents = true;
  m_layerList->SetSelection(m_doc.ActiveLayerIndex());
  m_suppressLayerEvents = false;
}

void MainFrame::OnBrushSizeChange(wxCommandEvent&) {
  if (m_brushSizeSlider) m_canvas->SetBrushSize(m_brushSizeSlider->GetValue());
}

void MainFrame::OnLayerList(wxCommandEvent&) {
  if (m_suppressLayerEvents) return;
  const int i = m_layerList->GetSelection();
  if (i == wxNOT_FOUND) return;
  m_doc.SetActiveLayerIndex(i);
  SyncChromeFromLayer();
  m_canvas->Refresh();
}

void MainFrame::OnOpacityChange(wxCommandEvent&) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  L->SetOpacity(static_cast<unsigned char>(m_opacitySlider->GetValue()));
  m_canvas->MarkCompositeDirty();
  m_canvas->Refresh();
}

void MainFrame::OnBlendChange(wxCommandEvent&) {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  const int sel = m_blendChoice->GetSelection();
  if (sel >= 0) L->SetBlendMode(static_cast<BlendMode>(sel));
  m_canvas->MarkCompositeDirty();
  m_canvas->Refresh();
}

void MainFrame::OnColourChange(wxColourPickerEvent&) {
  m_canvas->SetForeground(m_colourPicker->GetColour());
}

void MainFrame::OnLayerNew(wxCommandEvent&) {
  m_doc.AddLayer();
  RefreshChrome();
}

void MainFrame::OnLayerDelete(wxCommandEvent&) {
  m_doc.RemoveActiveLayer();
  RefreshChrome();
}

void MainFrame::OnLayerDuplicate(wxCommandEvent&) {
  m_doc.DuplicateActiveLayer();
  RefreshChrome();
}

void MainFrame::OnLayerUp(wxCommandEvent&) {
  const int i = m_doc.ActiveLayerIndex();
  if (i < 1) return;
  m_doc.MoveLayer(static_cast<size_t>(i), static_cast<size_t>(i - 1));
  m_history.PushApplied(MakeLayerReorderCommand(i, i - 1, _("Move layer")));
  RefreshChrome();
}

void MainFrame::OnLayerDown(wxCommandEvent&) {
  const int i = m_doc.ActiveLayerIndex();
  if (i < 0 || i >= static_cast<int>(m_doc.LayerCount()) - 1) return;
  m_doc.MoveLayer(static_cast<size_t>(i), static_cast<size_t>(i + 1));
  m_history.PushApplied(MakeLayerReorderCommand(i, i + 1, _("Move layer")));
  RefreshChrome();
}

void MainFrame::UpdateLayerList() {
  m_suppressLayerEvents = true;
  m_layerList->Clear();
  for (size_t i = 0; i < m_doc.LayerCount(); ++i) {
    const RasterLayer* L = m_doc.Layer(i);
    wxString label = L ? L->Name() : _("Layer");
    if (L && !L->Visible()) label = label + _("  (hidden)");
    m_layerList->Append(label);
  }
  m_layerList->SetSelection(m_doc.ActiveLayerIndex());
  m_suppressLayerEvents = false;
}

void MainFrame::UpdateHistoryList() {
  m_historyList->Clear();
  wxArrayString lines;
  m_history.AppendUndoDescriptions(lines);
  for (unsigned int i = 0; i < lines.GetCount(); ++i) m_historyList->Append(lines[i]);
}

void MainFrame::SyncChromeFromLayer() {
  RasterLayer* L = m_doc.Layer(static_cast<size_t>(m_doc.ActiveLayerIndex()));
  if (!L) return;
  m_suppressChrome = true;
  m_opacitySlider->SetValue(L->Opacity());
  m_blendChoice->SetSelection(static_cast<int>(L->GetBlendMode()));
  if (m_paintMaskCheck) m_paintMaskCheck->SetValue(m_canvas->PaintTargetMask());
  if (m_layerVisibleCheck) m_layerVisibleCheck->SetValue(L->Visible());
  if (m_layerLockCheck) m_layerLockCheck->SetValue(L->Locked());
  if (m_brushSizeSlider) m_brushSizeSlider->SetValue(m_canvas->GetBrushSize());
  if (m_maskEnabledCheck) {
    m_maskEnabledCheck->Enable(L->HasMask());
    m_maskEnabledCheck->SetValue(L->HasMask() && L->MaskEnabled());
  }
  m_suppressChrome = false;
}
