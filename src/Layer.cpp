#include "Layer.h"

#include <algorithm>

RasterLayer::RasterLayer(int width, int height, const wxString& name)
    : m_name(name) {
  m_image.Create(width, height);
  m_image.InitAlpha();
  unsigned char* a = m_image.GetAlpha();
  const int n = width * height;
  for (int i = 0; i < n; ++i) {
    a[i] = 0;
  }
}

void RasterLayer::CreateMaskWhite() {
  m_mask.Create(m_image.GetWidth(), m_image.GetHeight());
  m_mask.InitAlpha();
  std::fill(m_mask.GetAlpha(), m_mask.GetAlpha() + m_image.GetWidth() * m_image.GetHeight(), 255);
  m_maskEnabled = true;
}

void RasterLayer::ClearMask() {
  m_mask = wxImage();
  m_maskEnabled = false;
}

void RasterLayer::InvertMask() {
  if (!HasMask()) return;
  if (!m_mask.HasAlpha()) m_mask.InitAlpha();
  unsigned char* a = m_mask.GetAlpha();
  const int n = m_mask.GetWidth() * m_mask.GetHeight();
  for (int i = 0; i < n; ++i) a[i] = static_cast<unsigned char>(255 - a[i]);
}
