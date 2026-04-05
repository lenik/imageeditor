#pragma once

#include "EditorTypes.h"

#include <wx/image.h>
#include <wx/string.h>

class RasterLayer {
 public:
  RasterLayer(int width, int height, const wxString& name = "Layer");

  const wxImage& Image() const { return m_image; }
  wxImage& Image() { return m_image; }

  wxString Name() const { return m_name; }
  void SetName(const wxString& n) { m_name = n; }

  bool Visible() const { return m_visible; }
  void SetVisible(bool v) { m_visible = v; }

  unsigned char Opacity() const { return m_opacity; }
  void SetOpacity(unsigned char o) { m_opacity = o; }

  BlendMode GetBlendMode() const { return m_blend; }
  void SetBlendMode(BlendMode b) { m_blend = b; }

  bool Locked() const { return m_locked; }
  void SetLocked(bool l) { m_locked = l; }

  wxImage CloneImage() const { return m_image.Copy(); }

  void CreateMaskWhite();
  void ClearMask();
  void InvertMask();
  bool HasMask() const { return m_mask.IsOk() && m_mask.GetWidth() == m_image.GetWidth() &&
                                 m_mask.GetHeight() == m_image.GetHeight(); }
  bool MaskEnabled() const { return m_maskEnabled && HasMask(); }
  void SetMaskEnabled(bool e) { m_maskEnabled = e; }
  wxImage& Mask() { return m_mask; }
  const wxImage& Mask() const { return m_mask; }

 private:
  wxImage m_image;
  wxImage m_mask;
  wxString m_name;
  bool m_visible{true};
  unsigned char m_opacity{255};
  BlendMode m_blend{BlendMode::Normal};
  bool m_locked{false};
  bool m_maskEnabled{false};
};
