#include "SelectionOps.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

namespace SelectionOps {

namespace {

inline unsigned char MGet(const wxImage& m, int x, int y) {
  return m.HasAlpha() ? m.GetAlpha(x, y) : 0;
}

inline void MSet(wxImage& m, int x, int y, unsigned char v) {
  if (!m.HasAlpha()) m.InitAlpha();
  m.SetAlpha(x, y, v);
}

void BoxBlurAlpha(wxImage& m, int r) {
  if (r <= 0 || !m.IsOk()) return;
  const int w = m.GetWidth();
  const int h = m.GetHeight();
  std::vector<unsigned char> tmp(static_cast<size_t>(w * h));
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      int sum = 0;
      int cnt = 0;
      for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
          const int xx = x + dx;
          const int yy = y + dy;
          if (xx >= 0 && yy >= 0 && xx < w && yy < h) {
            sum += MGet(m, xx, yy);
            ++cnt;
          }
        }
      }
      tmp[static_cast<size_t>(y * w + x)] = static_cast<unsigned char>(sum / std::max(1, cnt));
    }
  }
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) MSet(m, x, y, tmp[static_cast<size_t>(y * w + x)]);
}

bool PointInPoly(int x, int y, const std::vector<wxPoint>& p) {
  if (p.size() < 3) return false;
  bool inside = false;
  for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
    const int yi = p[i].y;
    const int yj = p[j].y;
    if (yj == yi) continue;
    if (((yi > y) != (yj > y)) &&
        (x < (long long)(p[j].x - p[i].x) * (long long)(y - yi) / (long long)(yj - yi) + p[i].x))
      inside = !inside;
  }
  return inside;
}

int ColorDist2(const wxImage& img, int x, int y, int sx, int sy) {
  const int dr = static_cast<int>(img.GetRed(x, y)) - static_cast<int>(img.GetRed(sx, sy));
  const int dg = static_cast<int>(img.GetGreen(x, y)) - static_cast<int>(img.GetGreen(sx, sy));
  const int db = static_cast<int>(img.GetBlue(x, y)) - static_cast<int>(img.GetBlue(sx, sy));
  return dr * dr + dg * dg + db * db;
}

}  // namespace

wxImage CreateMask(int w, int h) {
  wxImage m(w, h);
  m.InitAlpha();
  unsigned char* a = m.GetAlpha();
  std::fill(a, a + w * h, 0);
  return m;
}

void Clear(wxImage& mask) {
  if (!mask.IsOk()) return;
  const int n = mask.GetWidth() * mask.GetHeight();
  if (mask.HasAlpha()) std::fill(mask.GetAlpha(), mask.GetAlpha() + n, 0);
}

wxRect BoundingRect(const wxImage& mask, unsigned char thresh) {
  if (!mask.IsOk()) return {};
  const int w = mask.GetWidth();
  const int h = mask.GetHeight();
  int minx = w, miny = h, maxx = -1, maxy = -1;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      if (MGet(mask, x, y) >= thresh) {
        minx = std::min(minx, x);
        miny = std::min(miny, y);
        maxx = std::max(maxx, x);
        maxy = std::max(maxy, y);
      }
    }
  }
  if (maxx < minx) return {};
  return wxRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
}

void Combine(wxImage& acc, const wxImage& incoming, SelectionCombineMode mode) {
  if (!incoming.IsOk()) return;
  if (mode == SelectionCombineMode::New) {
    acc = incoming.Copy();
    return;
  }
  if (!acc.IsOk() || acc.GetWidth() != incoming.GetWidth() || acc.GetHeight() != incoming.GetHeight()) {
    acc = incoming.Copy();
    return;
  }
  const int w = acc.GetWidth();
  const int h = acc.GetHeight();
  if (!acc.HasAlpha()) acc.InitAlpha();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const unsigned a = MGet(acc, x, y);
      const unsigned b = MGet(incoming, x, y);
      unsigned o = 0;
      switch (mode) {
        case SelectionCombineMode::Add:
          o = static_cast<unsigned char>(std::min(255, static_cast<int>(a) + static_cast<int>(b)));
          break;
        case SelectionCombineMode::Subtract:
          o = static_cast<unsigned char>(std::max(0, static_cast<int>(a) - static_cast<int>(b)));
          break;
        case SelectionCombineMode::Intersect:
          o = static_cast<unsigned char>(std::min(static_cast<int>(a), static_cast<int>(b)));
          break;
      }
      MSet(acc, x, y, static_cast<unsigned char>(o));
    }
  }
}

void Feather(wxImage& mask, int radiusPx) {
  if (radiusPx <= 0) return;
  const int passes = std::max(1, radiusPx / 2);
  for (int i = 0; i < passes; ++i) BoxBlurAlpha(mask, std::min(8, radiusPx));
}

void ApplyRect(wxImage& mask, const wxRect& r, bool ellipse, SelectionCombineMode mode, int featherPx) {
  if (!mask.IsOk() || r.width <= 0 || r.height <= 0) return;
  wxImage layer = CreateMask(mask.GetWidth(), mask.GetHeight());
  const int w = mask.GetWidth();
  const int h = mask.GetHeight();
  const double cx = r.x + r.width * 0.5;
  const double cy = r.y + r.height * 0.5;
  const double rx = r.width * 0.5;
  const double ry = r.height * 0.5;
  for (int y = std::max(0, r.y); y < std::min(h, r.y + r.height); ++y) {
    for (int x = std::max(0, r.x); x < std::min(w, r.x + r.width); ++x) {
      bool in = true;
      if (ellipse) {
        const double dx = (x + 0.5 - cx) / std::max(1e-6, rx);
        const double dy = (y + 0.5 - cy) / std::max(1e-6, ry);
        in = (dx * dx + dy * dy) <= 1.0;
      }
      if (in) MSet(layer, x, y, 255);
    }
  }
  Feather(layer, featherPx);
  Combine(mask, layer, mode);
}

void ApplyPolygon(wxImage& mask, const std::vector<wxPoint>& pts, SelectionCombineMode mode, int featherPx) {
  if (!mask.IsOk() || pts.size() < 3) return;
  wxImage layer = CreateMask(mask.GetWidth(), mask.GetHeight());
  const int w = mask.GetWidth();
  const int h = mask.GetHeight();
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      if (PointInPoly(x, y, pts)) MSet(layer, x, y, 255);
  Feather(layer, featherPx);
  Combine(mask, layer, mode);
}

void ApplyPolylineClosed(wxImage& mask, const std::vector<wxPoint>& pts, SelectionCombineMode mode, int featherPx) {
  if (pts.size() < 3) return;
  std::vector<wxPoint> closed = pts;
  ApplyPolygon(mask, closed, mode, featherPx);
}

bool Flood(const wxImage& rgbSource, wxImage& mask, int x, int y, int tolerance, SelectionCombineMode mode,
           int featherPx) {
  if (!rgbSource.IsOk() || !mask.IsOk()) return false;
  const int w = rgbSource.GetWidth();
  const int h = rgbSource.GetHeight();
  if (x < 0 || y < 0 || x >= w || y >= h) return false;
  const int tol2 = tolerance * tolerance * 3;
  wxImage layer = CreateMask(w, h);
  std::vector<char> vis(static_cast<size_t>(w * h), 0);
  std::queue<std::pair<int, int>> q;
  q.push({x, y});
  vis[static_cast<size_t>(y * w + x)] = 1;
  while (!q.empty()) {
    const auto p = q.front();
    q.pop();
    const int cx = p.first;
    const int cy = p.second;
    MSet(layer, cx, cy, 255);
    const int dxs[] = {-1, 1, 0, 0};
    const int dys[] = {0, 0, -1, 1};
    for (int d = 0; d < 4; ++d) {
      const int nx = cx + dxs[d];
      const int ny = cy + dys[d];
      if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
      const size_t idx = static_cast<size_t>(ny * w + nx);
      if (vis[idx]) continue;
      if (ColorDist2(rgbSource, nx, ny, x, y) <= tol2) {
        vis[idx] = 1;
        q.push({nx, ny});
      }
    }
  }
  Feather(layer, featherPx);
  Combine(mask, layer, mode);
  return true;
}

}  // namespace SelectionOps
