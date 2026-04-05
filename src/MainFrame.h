#pragma once

#include "Document.h"
#include "EditorTypes.h"
#include "History.h"

#include <wx/aui/framemanager.h>
#include <wx/arrstr.h>
#include <wx/frame.h>
#include <wx/event.h>
#include <wx/timer.h>
#include <functional>
#include <utility>
#include <vector>
#include <wx/image.h>
#include <wx/colour.h>
#include <wx/datetime.h>

class CanvasPanel;
class wxColourPickerEvent;
class wxAuiToolBar;
class wxPanel;
class wxCheckBox;
class wxButton;

class MainFrame : public wxFrame {
 public:
  MainFrame();
  ~MainFrame();

  void CommitLayerEdit(int layerIndex, const wxImage& before, wxString desc);
  void CommitMaskEdit(int layerIndex, const wxImage& before, wxString desc);
  void SetColourFromCanvas(const wxColour& c);
  void SetStatusDocPoint(const wxPoint& docPt);
  void ClearDocStatus();
  void RefreshRulers();
  void RefreshChrome();
  void ShowToolStub(const wxString& featureName);
  void OnCropRequested();

  Document& GetDocument() { return m_doc; }

  void OpenPaths(const wxArrayString& paths);

 private:
  void BuildMenu();
  void BuildLayout();
  void BuildToolbar(wxAuiToolBar* tb);
  void ApplyRasterFilter(const wxString& name, const std::function<void(wxImage&)>& op);

  void OnNew(wxCommandEvent&);
  void OnOpen(wxCommandEvent&);
  void OnSave(wxCommandEvent&);
  void OnOpenProject(wxCommandEvent&);
  void OnSaveProject(wxCommandEvent&);
  void OnFileAutosaveInfo(wxCommandEvent&);
  void OnTabletInfo(wxCommandEvent&);
  void OnExit(wxCommandEvent&);
  void OnUndo(wxCommandEvent&);
  void OnRedo(wxCommandEvent&);
  void OnPaste(wxCommandEvent&);
  void OnCopyMerged(wxCommandEvent&);
  void OnAbout(wxCommandEvent&);
  void OnZoomIn(wxCommandEvent&);
  void OnZoomOut(wxCommandEvent&);
  void OnZoomReset(wxCommandEvent&);
  void OnCropMenu(wxCommandEvent&);
  void OnSelectClear(wxCommandEvent&);
  void OnSelectCombineMode(wxCommandEvent&);
  void OnSelectFeather(wxCommandEvent&);
  void OnUpdateSelectCombine(wxUpdateUIEvent&);
  void OnViewGrid(wxCommandEvent&);
  void OnViewGuidesClear(wxCommandEvent&);
  void OnLayerAddMask(wxCommandEvent&);
  void OnFilterGaussian(wxCommandEvent&);
  void OnFilterUnsharp(wxCommandEvent&);
  void OnFilterEdge(wxCommandEvent&);
  void OnAdjBrightnessContrast(wxCommandEvent&);
  void OnAdjDesaturate(wxCommandEvent&);
  void OnUpdateViewGrid(wxUpdateUIEvent&);
  void OnEyedropperMode(wxCommandEvent&);
  void OnUpdateEyedropperMode(wxUpdateUIEvent&);
  void OnViewRulers(wxCommandEvent&);
  void OnUpdateViewRulers(wxUpdateUIEvent&);
  void OnViewSnapGrid(wxCommandEvent&);
  void OnUpdateViewSnapGrid(wxUpdateUIEvent&);
  void OnViewSnapGuides(wxCommandEvent&);
  void OnUpdateViewSnapGuides(wxUpdateUIEvent&);
  void OnViewGridSpacing(wxCommandEvent&);
  void OnGuideVertical(wxCommandEvent&);
  void OnGuideHorizontal(wxCommandEvent&);
  void OnLayerInvertMask(wxCommandEvent&);
  void OnLayerMaskToggleMenu(wxCommandEvent&);
  void OnUpdateLayerMaskMenu(wxUpdateUIEvent&);
  void OnTransformDialog(wxCommandEvent&);
  void OnFilterMotion(wxCommandEvent&);
  void OnFilterRadial(wxCommandEvent&);
  void OnFilterNoise(wxCommandEvent&);
  void OnFilterReduceNoise(wxCommandEvent&);
  void OnFilterEmboss(wxCommandEvent&);
  void OnFilterOil(wxCommandEvent&);
  void OnAdjLevels(wxCommandEvent&);
  void OnAdjHueSat(wxCommandEvent&);
  void OnAdjExposure(wxCommandEvent&);
  void OnAdjCurves(wxCommandEvent&);
  void OnAdjColorBalance(wxCommandEvent&);
  void OnGradientApply(wxCommandEvent&);
  void OnFileDocInfo(wxCommandEvent&);
  void OnFileBatchExport(wxCommandEvent&);
  void OnAutomationScript(wxCommandEvent&);
  void OnPluginStub(wxCommandEvent&);
  void OnHistorySnapshot(wxCommandEvent&);
  void OnSwatchPaint(wxPaintEvent&);
  void OnSwatchLeftDown(wxMouseEvent&);
  void OnSwatchAddClicked(wxCommandEvent&);
  void OnAutosaveTimer(wxTimerEvent&);
  void OnSelectWandTolerance(wxCommandEvent&);
  void OnPaintHRuler(wxPaintEvent&);
  void OnPaintVRuler(wxPaintEvent&);
  void OnPaintCorner(wxPaintEvent&);
  void OnPaintMaskCheck(wxCommandEvent&);
  void OnLayerLockCheck(wxCommandEvent&);
  void OnMaskEnabledProp(wxCommandEvent&);
  void OnLayerVisibleCheck(wxCommandEvent&);
  void OnBrushSizeChange(wxCommandEvent&);

  void OnLayerList(wxCommandEvent&);
  void OnOpacityChange(wxCommandEvent&);
  void OnBlendChange(wxCommandEvent&);
  void OnColourChange(wxColourPickerEvent&);
  void OnLayerNew(wxCommandEvent&);
  void OnLayerDelete(wxCommandEvent&);
  void OnLayerDuplicate(wxCommandEvent&);
  void OnLayerUp(wxCommandEvent&);
  void OnLayerDown(wxCommandEvent&);

  void OnTool(wxCommandEvent&);
  void ApplyTool(ToolId t);

  void UpdateLayerList();
  void UpdateHistoryList();
  void SyncChromeFromLayer();
  void InitDefaultSwatches();
  void UpdateSwatchPanelSize();

  wxAuiManager m_mgr;
  Document m_doc;
  History m_history;
  CanvasPanel* m_canvas{nullptr};
  class wxListBox* m_layerList{nullptr};
  class wxListBox* m_historyList{nullptr};
  class wxSlider* m_opacitySlider{nullptr};
  class wxSlider* m_brushSizeSlider{nullptr};
  class wxChoice* m_blendChoice{nullptr};
  class wxChoice* m_gradDirChoice{nullptr};
  class wxColourPickerCtrl* m_colourPicker{nullptr};
  class wxColourPickerCtrl* m_gradStartPicker{nullptr};
  class wxColourPickerCtrl* m_gradEndPicker{nullptr};
  wxPanel* m_cornerPanel{nullptr};
  wxPanel* m_hRuler{nullptr};
  wxPanel* m_vRuler{nullptr};
  wxCheckBox* m_paintMaskCheck{nullptr};
  wxCheckBox* m_layerVisibleCheck{nullptr};
  wxCheckBox* m_layerLockCheck{nullptr};
  wxCheckBox* m_maskEnabledCheck{nullptr};

  wxPanel* m_swatchesPanel{nullptr};
  wxButton* m_swatchAddBtn{nullptr};
  wxButton* m_gradApplyBtn{nullptr};
  std::vector<wxColour> m_swatches;
  std::vector<std::pair<wxString, std::vector<unsigned char>>> m_documentSnapshots;
  wxTimer m_autosaveTimer;
  wxDateTime m_lastAutosaveTime;

  bool m_suppressLayerEvents{false};
  bool m_suppressChrome{false};

  wxDECLARE_EVENT_TABLE();
};
