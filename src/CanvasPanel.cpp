#include "CanvasPanel.h"

#include "Document.h"
#include "History.h"
#include "Layer.h"
#include "MainFrame.h"
#include "SelectionOps.h"

#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/dcmemory.h>
#include <wx/textdlg.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

wxImage MakeCheckerboard(int w, int h, int cell = 10) {
  if (w <= 0 || h <= 0) return {};
  wxImage img(w, h);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const bool dark = (((x / cell) ^ (y / cell)) & 1) != 0;
      const unsigned char v = dark ? 140 : 190;
      img.SetRGB(x, y, v, v, v);
    }
  }
  return img;
}

wxImage FlattenOver(const wxImage& top, const wxImage& backdrop) {
  wxImage out = backdrop.Copy();
  const int w = top.GetWidth();
  const int h = top.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const unsigned char sa = top.HasAlpha() ? top.GetAlpha(x, y) : 255;
      const float a = sa / 255.f;
      const float ia = 1.f - a;
      const unsigned char tr = top.GetRed(x, y);
      const unsigned char tg = top.GetGreen(x, y);
      const unsigned char tb = top.GetBlue(x, y);
      const unsigned char br = backdrop.GetRed(x, y);
      const unsigned char bg = backdrop.GetGreen(x, y);
      const unsigned char bb = backdrop.GetBlue(x, y);
      out.SetRGB(x, y, static_cast<unsigned char>(tr * a + br * ia + 0.5f),
                 static_cast<unsigned char>(tg * a + bg * ia + 0.5f),
                 static_cast<unsigned char>(tb * a + bb * ia + 0.5f));
    }
  }
  return out;
}

void NormalizeSelectionRect(wxRect& r) {
  if (r.width < 0) {
    r.x += r.width;
    r.width = -r.width;
  }
  if (r.height < 0) {
    r.y += r.height;
    r.height = -r.height;
  }
}

void FinishPolygonSelection(Document* doc, std::vector<wxPoint>& pts) {
  if (!doc || pts.size() < 3) {
    pts.clear();
    return;
  }
  doc->SyncSelectionMaskSize();
  SelectionOps::ApplyPolygon(doc->SelectionMask(), pts, doc->GetSelectionCombineMode(),
                             doc->GetSelectionFeatherPx());
  pts.clear();
}

void BlendSrcSampleOntoLayer(wxImage& layer, int x, int y, unsigned char sr, unsigned char sg,
                             unsigned char sb, unsigned char sa, float cov) {
  if (cov <= 0.f) return;
  if (!layer.HasAlpha()) layer.InitAlpha();
  const float s = (sa / 255.f) * cov;
  const float inv = 1.f - s;
  const unsigned char br = layer.GetRed(x, y);
  const unsigned char bg = layer.GetGreen(x, y);
  const unsigned char bb = layer.GetBlue(x, y);
  const unsigned char ba = layer.GetAlpha(x, y);
  const float oa = s + (ba / 255.f) * inv;
  if (oa <= 1e-4f) {
    layer.SetRGB(x, y, 0, 0, 0);
    layer.SetAlpha(x, y, 0);
    return;
  }
  const float or_ = (sr / 255.f) * s + (br / 255.f) * (ba / 255.f) * inv;
  const float og = (sg / 255.f) * s + (bg / 255.f) * (ba / 255.f) * inv;
  const float ob = (sb / 255.f) * s + (bb / 255.f) * (ba / 255.f) * inv;
  layer.SetRGB(x, y, static_cast<unsigned char>(or_ / oa * 255.f + 0.5f),
               static_cast<unsigned char>(og / oa * 255.f + 0.5f),
               static_cast<unsigned char>(ob / oa * 255.f + 0.5f));
  layer.SetAlpha(x, y, static_cast<unsigned char>(oa * 255.f + 0.5f));
}

}  // namespace

wxBEGIN_EVENT_TABLE(CanvasPanel, wxScrolledWindow)
  EVT_PAINT(CanvasPanel::OnPaint)
  EVT_LEFT_DOWN(CanvasPanel::OnMouseDown)
  EVT_RIGHT_DOWN(CanvasPanel::OnRightDown)
  EVT_MOTION(CanvasPanel::OnMouseMove)
  EVT_LEAVE_WINDOW(CanvasPanel::OnLeaveWindow)
  EVT_SCROLLWIN(CanvasPanel::OnScrollWin)
  EVT_LEFT_UP(CanvasPanel::OnMouseUp)
  EVT_MOUSEWHEEL(CanvasPanel::OnMouseWheel)
  EVT_SIZE(CanvasPanel::OnSize)
  EVT_CHAR(CanvasPanel::OnChar)
wxEND_EVENT_TABLE()

CanvasPanel::CanvasPanel(MainFrame* host, wxWindow* parent, wxWindowID id)
    : wxScrolledWindow(parent, id, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxHSCROLL),
      m_host(host) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetScrollRate(16, 16);
}

void CanvasPanel::MarkCompositeDirty() { m_viewCacheDirty = true; }

void CanvasPanel::SetDocument(Document* doc) {
  m_doc = doc;
  m_hasSelection = false;
  MarkCompositeDirty();
  RefreshCanvas();
}

void CanvasPanel::SetTool(ToolId t) { m_tool = t; }

void CanvasPanel::SetZoom(double z) {
  const double nz = std::max(0.05, std::min(32.0, z));
  if (std::fabs(nz - m_zoom) > 1e-9) MarkCompositeDirty();
  m_zoom = nz;
  if (m_doc && m_doc->Width() > 0 && m_doc->Height() > 0) {
    const int zw = std::max(1, static_cast<int>(m_doc->Width() * m_zoom + 0.5));
    const int zh = std::max(1, static_cast<int>(m_doc->Height() * m_zoom + 0.5));
    SetVirtualSize(zw, zh);
  }
  m_host->RefreshRulers();
  Refresh();
}

void CanvasPanel::RefreshCanvas() {
  MarkCompositeDirty();
  SetZoom(m_zoom);
  Refresh();
}

void CanvasPanel::EnsureViewBitmap() {
  if (!m_viewCacheDirty && m_viewCache.IsOk()) return;
  m_viewCache = wxBitmap();
  if (!m_doc || m_doc->Width() <= 0 || m_doc->Height() <= 0) {
    m_viewCacheDirty = false;
    return;
  }
  wxImage view = MakeDisplayImage();
  if (!view.IsOk()) {
    m_viewCacheDirty = true;
    return;
  }
  m_viewCache = wxBitmap(view);
  m_viewCacheDirty = !m_viewCache.IsOk();
}

bool CanvasPanel::HasSelection() const {
  if (!m_doc) return false;
  if (m_doc->HasSelectionMask()) return true;
  if (m_selecting || m_lassoDragging) return true;
  if (!m_polyPoints.empty()) return true;
  if (m_hasSelection && m_selectionDoc.GetWidth() > 0 && m_selectionDoc.GetHeight() > 0) return true;
  return false;
}

wxRect CanvasPanel::SelectionInDoc() const {
  if (!m_doc) return {};
  if (m_selecting) {
    wxRect r(m_selAnchorDoc, m_lastDoc);
    NormalizeSelectionRect(r);
    r.Intersect(wxRect(0, 0, m_doc->Width(), m_doc->Height()));
    return r;
  }
  if (m_doc->HasSelectionMask()) return m_doc->SelectionBounds();
  if (m_hasSelection) return m_selectionDoc;
  return {};
}

void CanvasPanel::ClearSelection() {
  if (m_doc) m_doc->ClearSelectionMask();
  m_hasSelection = false;
  m_selectionIsEllipse = false;
  m_selecting = false;
  m_lassoDragging = false;
  m_shapeDragging = false;
  m_polyPoints.clear();
  m_lassoPoints.clear();
  MarkCompositeDirty();
  Refresh();
}

wxPoint CanvasPanel::ClientToDoc(wxPoint clientPt) const {
  int usx = 0;
  int usy = 0;
  CalcUnscrolledPosition(clientPt.x, clientPt.y, &usx, &usy);
  return wxPoint(static_cast<int>(usx / m_zoom), static_cast<int>(usy / m_zoom));
}

wxPoint CanvasPanel::DocToClient(wxPoint docPt) const {
  return wxPoint(static_cast<int>(docPt.x * m_zoom), static_cast<int>(docPt.y * m_zoom));
}

wxImage CanvasPanel::MakeDisplayImage() const {
  if (!m_doc || m_doc->Width() <= 0 || m_doc->Height() <= 0) return {};
  const int dw = m_doc->Width();
  const int dh = m_doc->Height();
  wxImage board = MakeCheckerboard(dw, dh);
  wxImage comp = m_doc->CompositeImage();
  if (!comp.IsOk() || comp.GetWidth() != dw || comp.GetHeight() != dh) return {};
  wxImage flat = FlattenOver(comp, board);
  if (!flat.IsOk()) return {};
  const int zw = std::max(1, static_cast<int>(dw * m_zoom + 0.5));
  const int zh = std::max(1, static_cast<int>(dh * m_zoom + 0.5));
  wxImage scaled = flat.Scale(zw, zh, wxIMAGE_QUALITY_BOX_AVERAGE);
  return scaled.IsOk() ? scaled : wxImage();
}

void CanvasPanel::StampDisc(wxImage& layer, int cx, int cy, int radius, bool hard, bool erase) {
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      const float d2 = static_cast<float>(dx * dx + dy * dy);
      if (d2 > r2 + 1e-3f) continue;
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 0 || y < 0 || x >= w || y >= h) continue;
      float cov = 1.f;
      if (!hard && r > 0) {
        const float d = std::sqrt(d2);
        cov = 1.f - d / static_cast<float>(r);
        if (cov < 0.f) cov = 0.f;
      }
      if (erase) {
        const unsigned char a = layer.GetAlpha(x, y);
        const unsigned char na =
            static_cast<unsigned char>(std::max(0, static_cast<int>(a * (1.f - cov) + 0.5f)));
        layer.SetAlpha(x, y, na);
        if (na == 0) layer.SetRGB(x, y, 0, 0, 0);
      } else {
        const unsigned char nr = m_fg.Red();
        const unsigned char ng = m_fg.Green();
        const unsigned char nb = m_fg.Blue();
        const unsigned char na = m_fg.Alpha();
        const unsigned char br = layer.GetRed(x, y);
        const unsigned char bg = layer.GetGreen(x, y);
        const unsigned char bb = layer.GetBlue(x, y);
        const unsigned char ba = layer.GetAlpha(x, y);
        const float s = (na / 255.f) * cov;
        const float inv = 1.f - s;
        const float oa = s + (ba / 255.f) * inv;
        if (oa <= 1e-4f) {
          layer.SetRGB(x, y, 0, 0, 0);
          layer.SetAlpha(x, y, 0);
          continue;
        }
        const float or_ = (nr / 255.f) * s + (br / 255.f) * (ba / 255.f) * inv;
        const float og = (ng / 255.f) * s + (bg / 255.f) * (ba / 255.f) * inv;
        const float ob = (nb / 255.f) * s + (bb / 255.f) * (ba / 255.f) * inv;
        layer.SetRGB(x, y, static_cast<unsigned char>(or_ / oa * 255.f + 0.5f),
                     static_cast<unsigned char>(og / oa * 255.f + 0.5f),
                     static_cast<unsigned char>(ob / oa * 255.f + 0.5f));
        layer.SetAlpha(x, y, static_cast<unsigned char>(oa * 255.f + 0.5f));
      }
    }
  }
}

void CanvasPanel::DrawBrushLine(wxImage& layer, wxPoint a, wxPoint b) {
  const int rad =
      (m_tool == ToolId::Pencil) ? 0 : std::max(0, m_brushSize / 2);
  const bool hard = (m_tool == ToolId::Pencil);
  const bool erase = (m_tool == ToolId::Eraser);
  const int steps = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y)));
  for (int i = 0; i <= steps; ++i) {
    const float t = steps == 0 ? 0.f : static_cast<float>(i) / static_cast<float>(steps);
    const int x = static_cast<int>(a.x + (b.x - a.x) * t + 0.5f);
    const int y = static_cast<int>(a.y + (b.y - a.y) * t + 0.5f);
    StampDisc(layer, x, y, rad, hard, erase);
  }
}

void CanvasPanel::StampCloneDisc(wxImage& snap, wxImage& layer, int cx, int cy, int radius, bool hard,
                                 wxPoint offset) {
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  const int sw = snap.GetWidth();
  const int sh = snap.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (static_cast<float>(dx * dx + dy * dy) > r2 + 1e-3f) continue;
      float cov = 1.f;
      if (!hard && r > 0) {
        const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
        cov = 1.f - d / static_cast<float>(r);
        if (cov < 0.f) cov = 0.f;
      }
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 0 || y < 0 || x >= w || y >= h) continue;
      const int sx = x + offset.x;
      const int sy = y + offset.y;
      if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
      const unsigned char nr = snap.GetRed(sx, sy);
      const unsigned char ng = snap.GetGreen(sx, sy);
      const unsigned char nb = snap.GetBlue(sx, sy);
      const unsigned char na = snap.HasAlpha() ? snap.GetAlpha(sx, sy) : 255;
      const unsigned char br = layer.GetRed(x, y);
      const unsigned char bg = layer.GetGreen(x, y);
      const unsigned char bb = layer.GetBlue(x, y);
      const unsigned char ba = layer.GetAlpha(x, y);
      const float s = (na / 255.f) * cov;
      const float inv = 1.f - s;
      const float oa = s + (ba / 255.f) * inv;
      if (oa <= 1e-4f) {
        layer.SetRGB(x, y, 0, 0, 0);
        layer.SetAlpha(x, y, 0);
        continue;
      }
      const float or_ = (nr / 255.f) * s + (br / 255.f) * (ba / 255.f) * inv;
      const float og = (ng / 255.f) * s + (bg / 255.f) * (ba / 255.f) * inv;
      const float ob = (nb / 255.f) * s + (bb / 255.f) * (ba / 255.f) * inv;
      layer.SetRGB(x, y, static_cast<unsigned char>(or_ / oa * 255.f + 0.5f),
                   static_cast<unsigned char>(og / oa * 255.f + 0.5f),
                   static_cast<unsigned char>(ob / oa * 255.f + 0.5f));
      layer.SetAlpha(x, y, static_cast<unsigned char>(oa * 255.f + 0.5f));
    }
  }
}

void CanvasPanel::DrawCloneLine(wxImage& snap, wxImage& layer, wxPoint a, wxPoint b, wxPoint offset, int radius,
                                bool hard) {
  const int steps = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y)));
  for (int i = 0; i <= steps; ++i) {
    const float t = steps == 0 ? 0.f : static_cast<float>(i) / static_cast<float>(steps);
    const int x = static_cast<int>(a.x + (b.x - a.x) * t + 0.5f);
    const int y = static_cast<int>(a.y + (b.y - a.y) * t + 0.5f);
    StampCloneDisc(snap, layer, x, y, radius, hard, offset);
  }
}

void CanvasPanel::StampBlurDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius) {
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  const int sw = snap.GetWidth();
  const int sh = snap.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (static_cast<float>(dx * dx + dy * dy) > r2 + 1e-3f) continue;
      float cov = 1.f;
      if (r > 0) {
        const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
        cov = 1.f - d / static_cast<float>(r);
        if (cov < 0.f) cov = 0.f;
      }
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 1 || y < 1 || x >= w - 1 || y >= h - 1) continue;
      long tr = 0, tg = 0, tb = 0, ta = 0;
      int cnt = 0;
      for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
          const int sx = x + ox;
          const int sy = y + oy;
          if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
          tr += snap.GetRed(sx, sy);
          tg += snap.GetGreen(sx, sy);
          tb += snap.GetBlue(sx, sy);
          ta += snap.HasAlpha() ? snap.GetAlpha(sx, sy) : 255;
          ++cnt;
        }
      }
      if (cnt <= 0) continue;
      BlendSrcSampleOntoLayer(layer, x, y, static_cast<unsigned char>(tr / cnt),
                              static_cast<unsigned char>(tg / cnt), static_cast<unsigned char>(tb / cnt),
                              static_cast<unsigned char>(ta / cnt), cov);
    }
  }
}

void CanvasPanel::StampSharpenDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius) {
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  const int sw = snap.GetWidth();
  const int sh = snap.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (static_cast<float>(dx * dx + dy * dy) > r2 + 1e-3f) continue;
      float cov = 1.f;
      if (r > 0) {
        const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
        cov = 1.f - d / static_cast<float>(r);
        if (cov < 0.f) cov = 0.f;
      }
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 1 || y < 1 || x >= w - 1 || y >= h - 1) continue;
      long tr = 0, tg = 0, tb = 0, ta = 0;
      int cnt = 0;
      for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
          const int sx = x + ox;
          const int sy = y + oy;
          if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
          tr += snap.GetRed(sx, sy);
          tg += snap.GetGreen(sx, sy);
          tb += snap.GetBlue(sx, sy);
          ta += snap.HasAlpha() ? snap.GetAlpha(sx, sy) : 255;
          ++cnt;
        }
      }
      if (cnt <= 0) continue;
      const unsigned char cr = snap.GetRed(x, y);
      const unsigned char cg = snap.GetGreen(x, y);
      const unsigned char cb = snap.GetBlue(x, y);
      const unsigned char ca = snap.HasAlpha() ? snap.GetAlpha(x, y) : 255;
      const float br = static_cast<float>(tr) / cnt;
      const float bg = static_cast<float>(tg) / cnt;
      const float bb = static_cast<float>(tb) / cnt;
      const auto sharpen = [](float c, float b) {
        const float o = c + 0.65f * (c - b);
        return static_cast<unsigned char>(std::max(0.f, std::min(255.f, o + 0.5f)));
      };
      BlendSrcSampleOntoLayer(layer, x, y, sharpen(static_cast<float>(cr), br), sharpen(static_cast<float>(cg), bg),
                              sharpen(static_cast<float>(cb), bb), ca, cov);
    }
  }
}

void CanvasPanel::StampSmudgeDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius, wxPoint pull) {
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  const int sw = snap.GetWidth();
  const int sh = snap.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  const float len = std::hypot(static_cast<float>(pull.x), static_cast<float>(pull.y));
  int pullx = 0;
  int pully = 0;
  if (len > 0.25f) {
    pullx = static_cast<int>(pull.x * static_cast<float>(r + 6) / len);
    pully = static_cast<int>(pull.y * static_cast<float>(r + 6) / len);
  }
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (static_cast<float>(dx * dx + dy * dy) > r2 + 1e-3f) continue;
      float cov = 1.f;
      if (r > 0) {
        const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
        cov = 1.f - d / static_cast<float>(r);
        if (cov < 0.f) cov = 0.f;
      }
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 0 || y < 0 || x >= w || y >= h) continue;
      int sx = x + pullx;
      int sy = y + pully;
      if (sx < 0) sx = 0;
      if (sy < 0) sy = 0;
      if (sx >= sw) sx = sw - 1;
      if (sy >= sh) sy = sh - 1;
      const unsigned char nr = snap.GetRed(sx, sy);
      const unsigned char ng = snap.GetGreen(sx, sy);
      const unsigned char nb = snap.GetBlue(sx, sy);
      const unsigned char na = snap.HasAlpha() ? snap.GetAlpha(sx, sy) : 255;
      BlendSrcSampleOntoLayer(layer, x, y, nr, ng, nb, na, cov);
    }
  }
}

void CanvasPanel::StampHealingDisc(const wxImage& snap, wxImage& layer, int cx, int cy, int radius, wxPoint offset) {
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  const int sw = snap.GetWidth();
  const int sh = snap.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (static_cast<float>(dx * dx + dy * dy) > r2 + 1e-3f) continue;
      float cov = 1.f;
      if (r > 0) {
        const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
        cov = 1.f - d / static_cast<float>(r);
        if (cov < 0.f) cov = 0.f;
      }
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 1 || y < 1 || x >= w - 1 || y >= h - 1) continue;
      const int ox = x + offset.x;
      const int oy = y + offset.y;
      if (ox < 1 || oy < 1 || ox >= sw - 1 || oy >= sh - 1) continue;
      long tr = 0, tg = 0, tb = 0, ta = 0;
      int cnt = 0;
      for (int oy2 = -1; oy2 <= 1; ++oy2) {
        for (int ox2 = -1; ox2 <= 1; ++ox2) {
          const int sx = ox + ox2;
          const int sy = oy + oy2;
          tr += snap.GetRed(sx, sy);
          tg += snap.GetGreen(sx, sy);
          tb += snap.GetBlue(sx, sy);
          ta += snap.HasAlpha() ? snap.GetAlpha(sx, sy) : 255;
          ++cnt;
        }
      }
      if (cnt <= 0) continue;
      BlendSrcSampleOntoLayer(layer, x, y, static_cast<unsigned char>(tr / cnt),
                              static_cast<unsigned char>(tg / cnt), static_cast<unsigned char>(tb / cnt),
                              static_cast<unsigned char>(ta / cnt), cov);
    }
  }
}

void CanvasPanel::DrawEffectBrushLine(wxImage& snap, wxImage& layer, wxPoint a, wxPoint b, int radius,
                                      wxPoint smudgePull) {
  const int steps = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y)));
  for (int i = 0; i <= steps; ++i) {
    const float t = steps == 0 ? 0.f : static_cast<float>(i) / static_cast<float>(steps);
    const int x = static_cast<int>(a.x + (b.x - a.x) * t + 0.5f);
    const int y = static_cast<int>(a.y + (b.y - a.y) * t + 0.5f);
    if (m_tool == ToolId::BlurTool)
      StampBlurDisc(snap, layer, x, y, radius);
    else if (m_tool == ToolId::SharpenTool)
      StampSharpenDisc(snap, layer, x, y, radius);
    else if (m_tool == ToolId::Smudge)
      StampSmudgeDisc(snap, layer, x, y, radius, smudgePull);
    else if (m_tool == ToolId::HealingBrush)
      StampHealingDisc(snap, layer, x, y, radius, m_healOffset);
  }
}

void CanvasPanel::DrawMaskBrushLine(wxImage& mask, wxPoint a, wxPoint b) {
  const int rad = (m_tool == ToolId::Pencil) ? 0 : std::max(0, m_brushSize / 2);
  const bool erase = (m_tool == ToolId::Eraser);
  const int steps = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y)));
  for (int i = 0; i <= steps; ++i) {
    const float t = steps == 0 ? 0.f : static_cast<float>(i) / static_cast<float>(steps);
    const int x = static_cast<int>(a.x + (b.x - a.x) * t + 0.5f);
    const int y = static_cast<int>(a.y + (b.y - a.y) * t + 0.5f);
    StampMaskDisc(mask, x, y, rad, erase);
  }
}

void CanvasPanel::StampMaskDisc(wxImage& mask, int cx, int cy, int radius, bool erase) {
  const int w = mask.GetWidth();
  const int h = mask.GetHeight();
  if (!mask.IsOk()) return;
  if (!mask.HasAlpha()) mask.InitAlpha();
  const int r = std::max(0, radius);
  const float r2 = static_cast<float>(r * r);
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (static_cast<float>(dx * dx + dy * dy) > r2 + 1e-3f) continue;
      const int x = cx + dx;
      const int y = cy + dy;
      if (x < 0 || y < 0 || x >= w || y >= h) continue;
      mask.SetAlpha(x, y, erase ? 0 : 255);
    }
  }
}

void CanvasPanel::DrawShapeRect(wxImage& layer, wxRect rect, bool ellipse, const wxColour& fill) {
  rect.Intersect(wxRect(0, 0, layer.GetWidth(), layer.GetHeight()));
  if (rect.width <= 0 || rect.height <= 0) return;
  if (!layer.HasAlpha()) layer.InitAlpha();
  const float fr = fill.Red() / 255.f;
  const float fg = fill.Green() / 255.f;
  const float fb = fill.Blue() / 255.f;
  const float fa = fill.Alpha() / 255.f;
  const double cx = rect.x + rect.width * 0.5;
  const double cy = rect.y + rect.height * 0.5;
  const double rx = rect.width * 0.5;
  const double ry = rect.height * 0.5;
  for (int y = rect.GetTop(); y < rect.GetBottom(); ++y) {
    for (int x = rect.GetLeft(); x < rect.GetRight(); ++x) {
      if (x < 0 || y < 0 || x >= layer.GetWidth() || y >= layer.GetHeight()) continue;
      bool inside = true;
      if (ellipse) {
        const double dx = (x + 0.5 - cx) / std::max(1e-6, rx);
        const double dy = (y + 0.5 - cy) / std::max(1e-6, ry);
        inside = (dx * dx + dy * dy) <= 1.0;
      }
      if (!inside) continue;
      const unsigned char br = layer.GetRed(x, y);
      const unsigned char bg = layer.GetGreen(x, y);
      const unsigned char bb = layer.GetBlue(x, y);
      const unsigned char ba = layer.GetAlpha(x, y);
      const float inv = 1.f - fa;
      const float oa = fa + (ba / 255.f) * inv;
      if (oa <= 1e-4f) {
        layer.SetRGB(x, y, 0, 0, 0);
        layer.SetAlpha(x, y, 0);
        continue;
      }
      const float or_ = fr * fa + (br / 255.f) * (ba / 255.f) * inv;
      const float og = fg * fa + (bg / 255.f) * (ba / 255.f) * inv;
      const float ob = fb * fa + (bb / 255.f) * (ba / 255.f) * inv;
      layer.SetRGB(x, y, static_cast<unsigned char>(or_ / oa * 255.f + 0.5f),
                   static_cast<unsigned char>(og / oa * 255.f + 0.5f),
                   static_cast<unsigned char>(ob / oa * 255.f + 0.5f));
      layer.SetAlpha(x, y, static_cast<unsigned char>(oa * 255.f + 0.5f));
    }
  }
}

wxColour CanvasPanel::SampleComposite(wxPoint docPt) const {
  if (!m_doc) return *wxBLACK;
  wxImage c = m_doc->CompositeImage();
  if (!c.IsOk()) return *wxBLACK;
  auto sample = [&](int x, int y) -> wxColour {
    if (x < 0 || y < 0 || x >= c.GetWidth() || y >= c.GetHeight()) return wxColour(0, 0, 0, 0);
    const unsigned char a = c.HasAlpha() ? c.GetAlpha(x, y) : 255;
    return wxColour(c.GetRed(x, y), c.GetGreen(x, y), c.GetBlue(x, y), a);
  };
  if (m_eyeMode == EyedropperSampleMode::Point) return sample(docPt.x, docPt.y);
  const int rad = m_eyeMode == EyedropperSampleMode::Average3x3 ? 1 : 2;
  long tr = 0, tg = 0, tb = 0, ta = 0;
  int n = 0;
  for (int dy = -rad; dy <= rad; ++dy) {
    for (int dx = -rad; dx <= rad; ++dx) {
      wxColour col = sample(docPt.x + dx, docPt.y + dy);
      if (col.Alpha() == 0) continue;
      tr += col.Red();
      tg += col.Green();
      tb += col.Blue();
      ta += col.Alpha();
      ++n;
    }
  }
  if (n <= 0) return sample(docPt.x, docPt.y);
  return wxColour(static_cast<unsigned char>(tr / n), static_cast<unsigned char>(tg / n),
                  static_cast<unsigned char>(tb / n), static_cast<unsigned char>(ta / n));
}

void CanvasPanel::ApplyShift(const wxImage& snapshot, wxImage& dest, int dx, int dy) {
  const int w = snapshot.GetWidth();
  const int h = snapshot.GetHeight();
  dest.Create(w, h);
  dest.InitAlpha();
  unsigned char* da = dest.GetAlpha();
  std::fill(da, da + w * h, 0);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int sx = x - dx;
      const int sy = y - dy;
      if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
      dest.SetRGB(x, y, snapshot.GetRed(sx, sy), snapshot.GetGreen(sx, sy),
                   snapshot.GetBlue(sx, sy));
      dest.SetAlpha(x, y, snapshot.HasAlpha() ? snapshot.GetAlpha(sx, sy) : 255);
    }
  }
}

void CanvasPanel::OnPaint(wxPaintEvent&) {
  wxAutoBufferedPaintDC dc(this);
  DoPrepareDC(dc);
  dc.SetBackground(*wxLIGHT_GREY_BRUSH);
  dc.Clear();
  if (!m_doc || m_doc->Width() <= 0 || m_doc->Height() <= 0) return;

  EnsureViewBitmap();
  if (m_viewCache.IsOk()) dc.DrawBitmap(m_viewCache, 0, 0);

  const double z = m_zoom;
  auto docToDev = [&](wxPoint d) {
    return wxPoint(static_cast<int>(d.x * z), static_cast<int>(d.y * z));
  };

  if (m_doc->ShowGrid()) {
    const int sp = std::max(2, m_doc->GridSpacing());
    dc.SetPen(wxPen(wxColour(70, 70, 90), 1, wxPENSTYLE_DOT));
    const int dw = m_doc->Width();
    const int dh = m_doc->Height();
    for (int x = 0; x <= dw; x += sp) {
      wxPoint a = docToDev(wxPoint(x, 0));
      wxPoint b = docToDev(wxPoint(x, dh));
      dc.DrawLine(a, b);
    }
    for (int y = 0; y <= dh; y += sp) {
      wxPoint a = docToDev(wxPoint(0, y));
      wxPoint b = docToDev(wxPoint(dw, y));
      dc.DrawLine(a, b);
    }
  }

  dc.SetPen(wxPen(wxColour(255, 220, 0), 1, wxPENSTYLE_DOT));
  for (int gx : m_doc->VerticalGuides()) {
    wxPoint a = docToDev(wxPoint(gx, 0));
    wxPoint b = docToDev(wxPoint(gx, m_doc->Height()));
    dc.DrawLine(a, b);
  }
  for (int gy : m_doc->HorizontalGuides()) {
    wxPoint a = docToDev(wxPoint(0, gy));
    wxPoint b = docToDev(wxPoint(m_doc->Width(), gy));
    dc.DrawLine(a, b);
  }

  auto drawMarquee = [&](wxRect r, bool ell) {
    NormalizeSelectionRect(r);
    if (r.width <= 0 || r.height <= 0) return;
    const int x = static_cast<int>(r.x * z);
    const int y = static_cast<int>(r.y * z);
    const int w = std::max(1, static_cast<int>(r.width * z));
    const int h = std::max(1, static_cast<int>(r.height * z));
    dc.SetPen(wxPen(*wxWHITE, 1, wxPENSTYLE_DOT));
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    if (ell)
      dc.DrawEllipse(x, y, w, h);
    else
      dc.DrawRectangle(x, y, w, h);
    dc.SetPen(wxPen(wxColour(80, 80, 255), 1, wxPENSTYLE_SOLID));
    if (ell)
      dc.DrawEllipse(x, y, w, h);
    else
      dc.DrawRectangle(x, y, w, h);
  };

  if (m_doc->HasSelectionMask() && !m_selecting)
    drawMarquee(m_doc->SelectionBounds(), false);

  if (m_hasSelection || m_selecting) {
    wxRect r = m_selecting ? wxRect(m_selAnchorDoc, m_lastDoc) : m_selectionDoc;
    const bool ell = m_selecting ? (m_tool == ToolId::EllipseSelect) : m_selectionIsEllipse;
    drawMarquee(r, ell);
  }

  if (m_shapeDragging) drawMarquee(wxRect(m_shapeAnchorDoc, m_lastDoc), m_tool == ToolId::ShapeEllipse);

  if (m_polyPoints.size() >= 2) {
    dc.SetPen(wxPen(wxColour(80, 80, 255), 1, wxPENSTYLE_SOLID));
    for (size_t i = 1; i < m_polyPoints.size(); ++i)
      dc.DrawLine(docToDev(m_polyPoints[i - 1]), docToDev(m_polyPoints[i]));
  }
  if (m_tool == ToolId::PolygonLasso && !m_polyPoints.empty()) {
    dc.SetPen(wxPen(wxColour(120, 120, 255), 1, wxPENSTYLE_DOT));
    dc.DrawLine(docToDev(m_polyPoints.back()), docToDev(m_lastDoc));
  }
  if (m_lassoDragging && m_lassoPoints.size() >= 2) {
    dc.SetPen(wxPen(wxColour(80, 80, 255), 1, wxPENSTYLE_SOLID));
    for (size_t i = 1; i < m_lassoPoints.size(); ++i)
      dc.DrawLine(docToDev(m_lassoPoints[i - 1]), docToDev(m_lassoPoints[i]));
  }
}

void CanvasPanel::OnSize(wxSizeEvent& e) {
  e.Skip();
}

void CanvasPanel::OnMouseWheel(wxMouseEvent& e) {
  const bool ctrlZoom =
      e.ControlDown() || e.CmdDown() || ((e.GetModifiers() & wxMOD_CONTROL) != 0);
  if (ctrlZoom) {
    const double step = e.GetWheelRotation() > 0 ? 1.15 : 1.0 / 1.15;
    SetZoom(m_zoom * step);
    return;
  }
  e.Skip();
}

void CanvasPanel::OnMouseDown(wxMouseEvent& e) {
  SetFocus();
  if (!m_doc || m_doc->Width() <= 0) return;
  wxPoint docPt = ClientToDoc(e.GetPosition());
  if (m_doc->SnapToGuides() || m_doc->SnapToGrid()) {
    docPt.x = m_doc->SnapCoord(docPt.x, false);
    docPt.y = m_doc->SnapCoord(docPt.y, true);
  }
  RasterLayer* L = m_doc->Layer(static_cast<size_t>(m_doc->ActiveLayerIndex()));
  const auto needLayer = [&]() { return L != nullptr && !L->Locked(); };

  if (m_tool == ToolId::Eyedropper) {
    m_host->SetColourFromCanvas(SampleComposite(docPt));
    return;
  }

  if (m_tool == ToolId::RectSelect || m_tool == ToolId::EllipseSelect) {
    m_doc->SyncSelectionMaskSize();
    m_selecting = true;
    m_selAnchorDoc = docPt;
    m_lastDoc = docPt;
    CaptureMouse();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Lasso) {
    m_doc->SyncSelectionMaskSize();
    m_lassoDragging = true;
    m_lassoPoints.clear();
    m_lassoPoints.push_back(docPt);
    CaptureMouse();
    Refresh();
    return;
  }

  if (m_tool == ToolId::PolygonLasso) {
    m_doc->SyncSelectionMaskSize();
    if (m_polyPoints.empty()) CaptureMouse();
    m_polyPoints.push_back(docPt);
    m_lastDoc = docPt;
    Refresh();
    return;
  }

  if (m_tool == ToolId::MagicWand) {
    m_doc->SyncSelectionMaskSize();
    wxImage src = m_doc->CompositeImage();
    if (src.IsOk())
      SelectionOps::Flood(src, m_doc->SelectionMask(), docPt.x, docPt.y, m_doc->GetWandTolerance(),
                          m_doc->GetSelectionCombineMode(), m_doc->GetSelectionFeatherPx());
    Refresh();
    return;
  }

  if (m_tool == ToolId::QuickSelect) {
    m_doc->SyncSelectionMaskSize();
    wxImage src = m_doc->CompositeImage();
    const int tol = std::min(255, m_doc->GetWandTolerance() * 2);
    if (src.IsOk())
      SelectionOps::Flood(src, m_doc->SelectionMask(), docPt.x, docPt.y, tol,
                          m_doc->GetSelectionCombineMode(), m_doc->GetSelectionFeatherPx());
    Refresh();
    return;
  }

  if (m_tool == ToolId::CloneStamp) {
    if (!needLayer()) return;
    if (e.ControlDown()) {
      m_cloneSrcDoc = docPt;
      m_cloneSourceValid = true;
      m_host->SetStatusText(_("Clone source set — paint without Ctrl to clone."), 0);
      return;
    }
    if (!m_cloneSourceValid) {
      m_host->SetStatusText(_("Ctrl+click to set clone source."), 0);
      return;
    }
    m_dragging = true;
    m_cloneBrushOrigin = docPt;
    m_cloneOffset = wxPoint(m_cloneSrcDoc.x - m_cloneBrushOrigin.x, m_cloneSrcDoc.y - m_cloneBrushOrigin.y);
    m_editSnapshot = L->CloneImage();
    m_editSnapshotMask = wxImage();
    m_editLayer = m_doc->ActiveLayerIndex();
    m_lastDoc = docPt;
    const int rad = std::max(0, m_brushSize / 2);
    StampCloneDisc(m_editSnapshot, L->Image(), docPt.x, docPt.y, rad, false, m_cloneOffset);
    CaptureMouse();
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::HealingBrush) {
    if (!needLayer()) return;
    if (e.ControlDown()) {
      m_healSrcDoc = docPt;
      m_healSourceValid = true;
      m_host->SetStatusText(_("Healing source set — paint without Ctrl to heal."), 0);
      return;
    }
    if (!m_healSourceValid) {
      m_host->SetStatusText(_("Ctrl+click to set healing source."), 0);
      return;
    }
    m_dragging = true;
    m_healBrushOrigin = docPt;
    m_healOffset =
        wxPoint(m_healSrcDoc.x - m_healBrushOrigin.x, m_healSrcDoc.y - m_healBrushOrigin.y);
    m_editSnapshot = L->CloneImage();
    m_editSnapshotMask = wxImage();
    m_editLayer = m_doc->ActiveLayerIndex();
    m_lastDoc = docPt;
    const int rad = std::max(0, m_brushSize / 2);
    StampHealingDisc(m_editSnapshot, L->Image(), docPt.x, docPt.y, rad, m_healOffset);
    CaptureMouse();
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Smudge || m_tool == ToolId::BlurTool || m_tool == ToolId::SharpenTool) {
    if (!needLayer()) return;
    m_dragging = true;
    m_editSnapshot = L->CloneImage();
    m_editSnapshotMask = wxImage();
    m_editLayer = m_doc->ActiveLayerIndex();
    m_lastDoc = docPt;
    const int rad = std::max(0, m_brushSize / 2);
    if (m_tool == ToolId::BlurTool)
      StampBlurDisc(m_editSnapshot, L->Image(), docPt.x, docPt.y, rad);
    else if (m_tool == ToolId::SharpenTool)
      StampSharpenDisc(m_editSnapshot, L->Image(), docPt.x, docPt.y, rad);
    else
      StampSmudgeDisc(m_editSnapshot, L->Image(), docPt.x, docPt.y, rad, wxPoint(0, 0));
    CaptureMouse();
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Crop) {
    m_host->OnCropRequested();
    return;
  }

  if (m_tool == ToolId::Text) {
    if (!needLayer()) return;
    wxTextEntryDialog dlg(GetParent(), _("Enter text"), _("Text"));
    if (dlg.ShowModal() != wxID_OK) return;
    const wxString text = dlg.GetValue();
    if (text.IsEmpty()) return;
    const wxFont font(20, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);
    wxClientDC cdc(this);
    cdc.SetFont(font);
    const wxSize te = cdc.GetTextExtent(text);
    const int bw = std::max(8, te.GetWidth() + 4);
    const int bh = std::max(8, te.GetHeight() + 4);
    wxBitmap bmp(bw, bh, 32);
    wxMemoryDC mdc;
    mdc.SelectObject(bmp);
    mdc.SetBackground(*wxWHITE_BRUSH);
    mdc.Clear();
    mdc.SetFont(font);
    mdc.SetTextForeground(m_fg);
    mdc.DrawText(text, 2, 2);
    mdc.SelectObject(wxNullBitmap);
    wxImage tim = bmp.ConvertToImage();
    if (!tim.IsOk()) return;
    if (!tim.HasAlpha()) tim.InitAlpha();
    wxImage snap = L->CloneImage();
    wxImage& im = L->Image();
    for (int yy = 0; yy < tim.GetHeight(); ++yy) {
      for (int xx = 0; xx < tim.GetWidth(); ++xx) {
        if (tim.GetRed(xx, yy) >= 250 && tim.GetGreen(xx, yy) >= 250 && tim.GetBlue(xx, yy) >= 250) continue;
        const int lx = docPt.x + xx;
        const int ly = docPt.y + yy;
        if (lx < 0 || ly < 0 || lx >= im.GetWidth() || ly >= im.GetHeight()) continue;
        const unsigned char tr = tim.GetRed(xx, yy);
        const unsigned char tg = tim.GetGreen(xx, yy);
        const unsigned char tb = tim.GetBlue(xx, yy);
        const unsigned char ta = tim.HasAlpha() ? tim.GetAlpha(xx, yy) : 255;
        if (ta == 0) continue;
        const unsigned char br = im.GetRed(lx, ly);
        const unsigned char bg = im.GetGreen(lx, ly);
        const unsigned char bb = im.GetBlue(lx, ly);
        const unsigned char ba = im.GetAlpha(lx, ly);
        const float fa = ta / 255.f;
        const float inv = 1.f - fa;
        const float oa = fa + (ba / 255.f) * inv;
        if (oa <= 1e-4f) continue;
        const float fr = tr / 255.f * fa + br / 255.f * (ba / 255.f) * inv;
        const float fg_ = tg / 255.f * fa + bg / 255.f * (ba / 255.f) * inv;
        const float fb_ = tb / 255.f * fa + bb / 255.f * (ba / 255.f) * inv;
        im.SetRGB(lx, ly, static_cast<unsigned char>(fr / oa * 255.f + 0.5f),
                  static_cast<unsigned char>(fg_ / oa * 255.f + 0.5f),
                  static_cast<unsigned char>(fb_ / oa * 255.f + 0.5f));
        im.SetAlpha(lx, ly, static_cast<unsigned char>(oa * 255.f + 0.5f));
      }
    }
    m_host->CommitLayerEdit(m_doc->ActiveLayerIndex(), snap, _("Text"));
    MarkCompositeDirty();
    Refresh();
    m_host->RefreshChrome();
    return;
  }

  if (m_tool == ToolId::ShapeRect || m_tool == ToolId::ShapeEllipse) {
    if (!needLayer()) return;
    m_shapeDragging = true;
    m_shapeAnchorDoc = docPt;
    m_lastDoc = docPt;
    CaptureMouse();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Line) {
    if (!needLayer()) return;
    m_dragging = true;
    m_lastDoc = docPt;
    m_editSnapshot = L->CloneImage();
    m_editSnapshotMask = wxImage();
    m_editLayer = m_doc->ActiveLayerIndex();
    CaptureMouse();
    return;
  }

  if (m_tool == ToolId::Move) {
    if (!needLayer()) return;
    m_dragging = true;
    m_moveOriginDoc = docPt;
    m_editSnapshot = L->CloneImage();
    m_editSnapshotMask = wxImage();
    m_editLayer = m_doc->ActiveLayerIndex();
    m_lastDoc = docPt;
    CaptureMouse();
    return;
  }

  if (m_tool == ToolId::Brush || m_tool == ToolId::Pencil || m_tool == ToolId::Eraser) {
    if (!needLayer()) return;
    if (m_paintMask) {
      if (!L->HasMask()) {
        L->CreateMaskWhite();
        L->SetMaskEnabled(true);
      }
      m_dragging = true;
      m_editSnapshotMask = L->Mask().Copy();
      m_editSnapshot = wxImage();
      m_editLayer = m_doc->ActiveLayerIndex();
      m_lastDoc = docPt;
      DrawMaskBrushLine(L->Mask(), docPt, docPt);
      CaptureMouse();
      MarkCompositeDirty();
      Refresh();
      return;
    }
    m_dragging = true;
    m_editSnapshot = L->CloneImage();
    m_editSnapshotMask = wxImage();
    m_editLayer = m_doc->ActiveLayerIndex();
    m_lastDoc = docPt;
    DrawBrushLine(L->Image(), docPt, docPt);
    CaptureMouse();
    MarkCompositeDirty();
    Refresh();
  }
}

void CanvasPanel::OnMouseMove(wxMouseEvent& e) {
  if (!m_doc) return;
  wxPoint docPt = ClientToDoc(e.GetPosition());
  if (m_doc->SnapToGuides() || m_doc->SnapToGrid()) {
    docPt.x = m_doc->SnapCoord(docPt.x, false);
    docPt.y = m_doc->SnapCoord(docPt.y, true);
  }
  m_host->SetStatusDocPoint(docPt);
  RasterLayer* L = m_doc->Layer(static_cast<size_t>(m_doc->ActiveLayerIndex()));

  if (m_tool == ToolId::PolygonLasso && !m_polyPoints.empty()) {
    m_lastDoc = docPt;
    Refresh();
    return;
  }

  if (m_lassoDragging) {
    if (!m_lassoPoints.empty()) {
      const wxPoint& prev = m_lassoPoints.back();
      if (std::hypot(static_cast<double>(docPt.x - prev.x), static_cast<double>(docPt.y - prev.y)) >=
          2.0)
        m_lassoPoints.push_back(docPt);
    }
    Refresh();
    return;
  }

  if (m_shapeDragging) {
    m_lastDoc = docPt;
    Refresh();
    return;
  }

  if (m_selecting) {
    m_lastDoc = docPt;
    Refresh();
    return;
  }

  if (!m_dragging || !L || L->Locked()) return;

  if (m_tool == ToolId::Move) {
    const int dx = docPt.x - m_moveOriginDoc.x;
    const int dy = docPt.y - m_moveOriginDoc.y;
    wxImage shifted;
    ApplyShift(m_editSnapshot, shifted, dx, dy);
    L->Image() = shifted;
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::CloneStamp) {
    const int rad = std::max(0, m_brushSize / 2);
    DrawCloneLine(m_editSnapshot, L->Image(), m_lastDoc, docPt, m_cloneOffset, rad, false);
    m_lastDoc = docPt;
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::HealingBrush) {
    const int rad = std::max(0, m_brushSize / 2);
    DrawEffectBrushLine(m_editSnapshot, L->Image(), m_lastDoc, docPt, rad, wxPoint(0, 0));
    m_lastDoc = docPt;
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Smudge || m_tool == ToolId::BlurTool || m_tool == ToolId::SharpenTool) {
    const int rad = std::max(0, m_brushSize / 2);
    const wxPoint pull(docPt.x - m_lastDoc.x, docPt.y - m_lastDoc.y);
    DrawEffectBrushLine(m_editSnapshot, L->Image(), m_lastDoc, docPt, rad, pull);
    m_lastDoc = docPt;
    MarkCompositeDirty();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Brush || m_tool == ToolId::Pencil || m_tool == ToolId::Eraser) {
    if (m_paintMask && L->HasMask()) {
      DrawMaskBrushLine(L->Mask(), m_lastDoc, docPt);
    } else {
      DrawBrushLine(L->Image(), m_lastDoc, docPt);
    }
    m_lastDoc = docPt;
    MarkCompositeDirty();
    Refresh();
    return;
  }
}

void CanvasPanel::OnMouseUp(wxMouseEvent& e) {
  if (m_lassoDragging) {
    if (HasCapture()) ReleaseMouse();
    m_lassoDragging = false;
    if (m_doc) {
      m_doc->SyncSelectionMaskSize();
      if (m_lassoPoints.size() >= 3)
        SelectionOps::ApplyPolylineClosed(m_doc->SelectionMask(), m_lassoPoints,
                                           m_doc->GetSelectionCombineMode(),
                                           m_doc->GetSelectionFeatherPx());
    }
    m_lassoPoints.clear();
    Refresh();
    return;
  }

  if (m_shapeDragging) {
    if (HasCapture()) ReleaseMouse();
    m_shapeDragging = false;
    if (!m_doc) return;
    RasterLayer* L = m_doc->Layer(static_cast<size_t>(m_doc->ActiveLayerIndex()));
    if (!L || L->Locked()) return;
    wxPoint endPt = ClientToDoc(e.GetPosition());
    wxRect r(m_shapeAnchorDoc, endPt);
    NormalizeSelectionRect(r);
    r.Intersect(wxRect(0, 0, m_doc->Width(), m_doc->Height()));
    if (r.width > 0 && r.height > 0) {
      wxImage snap = L->CloneImage();
      DrawShapeRect(L->Image(), r, m_tool == ToolId::ShapeEllipse, m_fg);
      m_host->CommitLayerEdit(m_doc->ActiveLayerIndex(), snap,
                              m_tool == ToolId::ShapeEllipse ? _("Ellipse shape") : _("Rectangle shape"));
    }
    MarkCompositeDirty();
    Refresh();
    m_host->RefreshChrome();
    return;
  }

  if (m_selecting) {
    if (HasCapture()) ReleaseMouse();
    m_selecting = false;
    if (!m_doc) return;
    wxRect r(m_selAnchorDoc, ClientToDoc(e.GetPosition()));
    NormalizeSelectionRect(r);
    r.Intersect(wxRect(0, 0, m_doc->Width(), m_doc->Height()));
    if (r.width > 0 && r.height > 0) {
      m_doc->SyncSelectionMaskSize();
      SelectionOps::ApplyRect(m_doc->SelectionMask(), r, m_tool == ToolId::EllipseSelect,
                            m_doc->GetSelectionCombineMode(), m_doc->GetSelectionFeatherPx());
    }
    Refresh();
    return;
  }

  if (!m_dragging) return;
  m_dragging = false;
  if (HasCapture()) ReleaseMouse();

  if (!m_doc) return;
  RasterLayer* L = m_doc->Layer(static_cast<size_t>(m_doc->ActiveLayerIndex()));
  if (!L || m_editLayer < 0) return;

  if (m_tool == ToolId::Line) {
    const wxPoint b = ClientToDoc(e.GetPosition());
    DrawBrushLine(L->Image(), m_lastDoc, b);
    m_host->CommitLayerEdit(m_editLayer, m_editSnapshot, _("Line"));
    m_editLayer = -1;
    m_editSnapshotMask = wxImage();
    MarkCompositeDirty();
    Refresh();
    m_host->RefreshChrome();
    return;
  }

  if (m_tool == ToolId::Move) {
    m_host->CommitLayerEdit(m_editLayer, m_editSnapshot, _("Move"));
    m_editLayer = -1;
    m_editSnapshotMask = wxImage();
    m_host->RefreshChrome();
    Refresh();
    return;
  }

  if (m_tool == ToolId::CloneStamp) {
    m_host->CommitLayerEdit(m_editLayer, m_editSnapshot, _("Clone stamp"));
    m_editLayer = -1;
    m_host->RefreshChrome();
    Refresh();
    return;
  }

  if (m_tool == ToolId::HealingBrush) {
    m_host->CommitLayerEdit(m_editLayer, m_editSnapshot, _("Healing brush"));
    m_editLayer = -1;
    m_editSnapshotMask = wxImage();
    m_host->RefreshChrome();
    Refresh();
    return;
  }

  if (m_tool == ToolId::BlurTool || m_tool == ToolId::SharpenTool || m_tool == ToolId::Smudge) {
    wxString label = _("Blur");
    if (m_tool == ToolId::SharpenTool) label = _("Sharpen");
    if (m_tool == ToolId::Smudge) label = _("Smudge");
    m_host->CommitLayerEdit(m_editLayer, m_editSnapshot, std::move(label));
    m_editLayer = -1;
    m_editSnapshotMask = wxImage();
    m_host->RefreshChrome();
    Refresh();
    return;
  }

  if (m_tool == ToolId::Brush || m_tool == ToolId::Pencil || m_tool == ToolId::Eraser) {
    wxString label = _("Brush");
    if (m_tool == ToolId::Pencil) label = _("Pencil");
    if (m_tool == ToolId::Eraser) label = _("Eraser");
    if (m_editSnapshotMask.IsOk()) {
      m_host->CommitMaskEdit(m_editLayer, m_editSnapshotMask, std::move(label));
      m_editSnapshotMask = wxImage();
    } else {
      m_host->CommitLayerEdit(m_editLayer, m_editSnapshot, std::move(label));
    }
    m_editLayer = -1;
    m_host->RefreshChrome();
    Refresh();
  }
}

void CanvasPanel::OnLeaveWindow(wxMouseEvent& e) {
  m_host->ClearDocStatus();
  e.Skip();
}

void CanvasPanel::OnScrollWin(wxScrollWinEvent& e) {
  m_host->RefreshRulers();
  e.Skip();
}

void CanvasPanel::OnChar(wxKeyEvent& e) {
  if (e.GetKeyCode() == WXK_ESCAPE) {
    if (HasCapture()) ReleaseMouse();
    m_polyPoints.clear();
    m_lassoPoints.clear();
    m_selecting = false;
    m_lassoDragging = false;
    m_shapeDragging = false;
    m_dragging = false;
    Refresh();
    return;
  }
  if (m_tool == ToolId::PolygonLasso && e.GetKeyCode() == WXK_RETURN) {
    if (m_doc) FinishPolygonSelection(m_doc, m_polyPoints);
    if (HasCapture()) ReleaseMouse();
    Refresh();
    return;
  }
  e.Skip();
}

void CanvasPanel::OnRightDown(wxMouseEvent& e) {
  if (m_tool == ToolId::PolygonLasso && m_polyPoints.size() >= 3) {
    if (m_doc) FinishPolygonSelection(m_doc, m_polyPoints);
    if (HasCapture()) ReleaseMouse();
    Refresh();
    return;
  }
  e.Skip();
}
