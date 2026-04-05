#include "Document.h"

#include "SelectionOps.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include <wx/filename.h>
#include <wx/gdicmn.h>
#include <wx/image.h>
#include <wx/mstream.h>
#include <wx/strconv.h>
#include <wx/stream.h>
#include <wx/wfstream.h>

namespace {

inline float Cl01(float x) { return std::max(0.f, std::min(1.f, x)); }

inline float BlendChannel(float b, float s, BlendMode mode) {
  switch (mode) {
    case BlendMode::Normal:
      return s;
    case BlendMode::Multiply:
      return b * s;
    case BlendMode::Screen:
      return 1.f - (1.f - b) * (1.f - s);
    case BlendMode::Overlay:
      return (b < 0.5f) ? (2.f * b * s) : (1.f - 2.f * (1.f - b) * (1.f - s));
    case BlendMode::SoftLight: {
      if (s <= 0.5f)
        return b - (1.f - 2.f * s) * b * (1.f - b);
      float d = (b < 0.25f) ? ((16.f * b - 12.f) * b + 4.f) * b : std::sqrt(b);
      return b + (2.f * s - 1.f) * (d - b);
    }
    case BlendMode::HardLight:
      return BlendChannel(s, b, BlendMode::Overlay);
    case BlendMode::ColorDodge:
      return (s >= 1.f) ? 1.f : Cl01(b / (1.f - s));
    case BlendMode::ColorBurn:
      return (s <= 0.f) ? 0.f : Cl01(1.f - (1.f - b) / s);
    case BlendMode::Difference:
      return std::fabs(b - s);
    case BlendMode::Addition:
      return Cl01(b + s);
    case BlendMode::Subtract:
      return Cl01(b - s);
  }
  return s;
}

inline void BlendPixel(float Br, float Bg, float Bb, float Ba, float Sr, float Sg, float Sb,
                       float Sa, BlendMode mode, float& Or, float& Og, float& Ob, float& Oa) {
  const float sr = BlendChannel(Br, Sr, mode);
  const float sg = BlendChannel(Bg, Sg, mode);
  const float sb = BlendChannel(Bb, Sb, mode);
  const float inv = 1.f - Sa;
  Oa = Sa + Ba * inv;
  if (Oa <= 1e-8f) {
    Or = Og = Ob = Oa = 0.f;
    return;
  }
  Or = sr * Sa + Br * Ba * inv;
  Og = sg * Sa + Bg * Ba * inv;
  Ob = sb * Sa + Bb * Ba * inv;
  Or /= Oa;
  Og /= Oa;
  Ob /= Oa;
}

}  // namespace

void Document::SyncSelectionMaskSize() {
  if (m_width <= 0 || m_height <= 0) {
    m_selectionMask = wxImage();
    return;
  }
  if (!m_selectionMask.IsOk() || m_selectionMask.GetWidth() != m_width ||
      m_selectionMask.GetHeight() != m_height)
    m_selectionMask = SelectionOps::CreateMask(m_width, m_height);
}

void Document::New(int width, int height) {
  m_width = width;
  m_height = height;
  m_layers.clear();
  m_active = 0;
  m_layers.push_back(std::make_unique<RasterLayer>(width, height, "Background"));
  SyncSelectionMaskSize();
}

bool Document::HasSelectionMask() const {
  if (!m_selectionMask.IsOk()) return false;
  const wxRect b = SelectionOps::BoundingRect(m_selectionMask);
  return b.width > 0 && b.height > 0;
}

wxRect Document::SelectionBounds() const {
  if (!m_selectionMask.IsOk()) return {};
  return SelectionOps::BoundingRect(m_selectionMask);
}

void Document::ClearSelectionMask() {
  if (m_selectionMask.IsOk()) SelectionOps::Clear(m_selectionMask);
}

void Document::AddVerticalGuide(int x) {
  if (x >= 0 && x < m_width) m_vGuides.push_back(x);
}

void Document::AddHorizontalGuide(int y) {
  if (y >= 0 && y < m_height) m_hGuides.push_back(y);
}

void Document::ClearGuides() {
  m_vGuides.clear();
  m_hGuides.clear();
}

int Document::SnapCoord(int docCoord, bool horizontal) const {
  int c = docCoord;
  if (m_snapToGrid) {
    const int sp = std::max(2, m_gridSpacing);
    const int g = static_cast<int>(std::lround(static_cast<double>(c) / sp) * sp);
    if (std::abs(g - c) <= sp / 2 + 2) c = g;
  }
  if (!m_snapToGuides) return c;
  const std::vector<int>& G = horizontal ? m_hGuides : m_vGuides;
  int best = c;
  int bestd = 8;
  for (int g : G) {
    const int d = std::abs(g - c);
    if (d < bestd) {
      bestd = d;
      best = g;
    }
  }
  return best;
}

RasterLayer* Document::Layer(size_t i) {
  if (i >= m_layers.size()) return nullptr;
  return m_layers[i].get();
}

const RasterLayer* Document::Layer(size_t i) const {
  if (i >= m_layers.size()) return nullptr;
  return m_layers[i].get();
}

void Document::SetActiveLayerIndex(int i) {
  if (i < 0 || i >= static_cast<int>(m_layers.size())) return;
  m_active = i;
}

void Document::AddLayer(const wxString& name) {
  if (m_width <= 0 || m_height <= 0) return;
  m_layers.push_back(std::make_unique<RasterLayer>(m_width, m_height, name));
  m_active = static_cast<int>(m_layers.size() - 1);
}

void Document::DuplicateActiveLayer() {
  if (m_active < 0 || m_active >= static_cast<int>(m_layers.size())) return;
  const RasterLayer* src = Layer(static_cast<size_t>(m_active));
  auto copy = std::make_unique<RasterLayer>(m_width, m_height, src->Name() + " copy");
  copy->Image() = src->CloneImage();
  copy->SetVisible(src->Visible());
  copy->SetOpacity(src->Opacity());
  copy->SetBlendMode(src->GetBlendMode());
  copy->SetLocked(src->Locked());
  if (src->HasMask()) {
    copy->Mask() = src->Mask().Copy();
    copy->SetMaskEnabled(src->MaskEnabled());
  }
  m_layers.insert(m_layers.begin() + m_active + 1, std::move(copy));
  m_active++;
}

void Document::RemoveActiveLayer() {
  if (m_layers.size() <= 1) return;
  m_layers.erase(m_layers.begin() + m_active);
  if (m_active >= static_cast<int>(m_layers.size()))
    m_active = static_cast<int>(m_layers.size() - 1);
}

void Document::MoveLayer(size_t from, size_t to) {
  if (from >= m_layers.size() || to >= m_layers.size() || from == to) return;
  auto node = std::move(m_layers[from]);
  m_layers.erase(m_layers.begin() + from);
  if (to > from) --to;
  m_layers.insert(m_layers.begin() + to, std::move(node));
  m_active = static_cast<int>(to);
}

void Document::CropToRect(const wxRect& rect) {
  wxRect c = rect;
  c.Intersect(wxRect(0, 0, m_width, m_height));
  if (c.width <= 0 || c.height <= 0) return;
  m_width = c.width;
  m_height = c.height;
  for (auto& pl : m_layers) {
    wxImage& img = pl->Image();
    wxImage sub = img.GetSubImage(c);
    img = sub;
    if (pl->HasMask()) {
      wxImage ms = pl->Mask().GetSubImage(c);
      pl->Mask() = ms;
    }
  }
  if (m_selectionMask.IsOk()) {
    wxImage sm = m_selectionMask.GetSubImage(c);
    m_selectionMask = sm;
  } else
    SyncSelectionMaskSize();
}

bool Document::ImportFlatten(const wxString& path, wxString* err) {
  wxImage img;
  if (!img.LoadFile(path)) {
    if (err) *err = _("Could not load image.");
    return false;
  }
  if (!img.HasAlpha()) img.InitAlpha();
  m_width = img.GetWidth();
  m_height = img.GetHeight();
  m_layers.clear();
  m_layers.push_back(std::make_unique<RasterLayer>(m_width, m_height, wxFileName(path).GetName()));
  m_layers[0]->Image() = img;
  m_active = 0;
  SyncSelectionMaskSize();
  return true;
}

bool Document::OpenImagePaths(const wxArrayString& paths, wxString* err) {
  if (paths.IsEmpty()) return true;

  std::vector<wxImage> images;
  wxArrayString names;
  images.reserve(paths.GetCount());
  for (size_t i = 0; i < paths.GetCount(); ++i) {
    wxImage img;
    if (!img.LoadFile(paths[i])) {
      if (err) *err = wxString::Format(_("Could not load: %s"), paths[i]);
      return false;
    }
    if (!img.HasAlpha()) img.InitAlpha();
    images.push_back(std::move(img));
    names.Add(wxFileName(paths[i]).GetFullName());
  }

  int W = 0;
  int H = 0;
  for (const wxImage& im : images) {
    W = std::max(W, im.GetWidth());
    H = std::max(H, im.GetHeight());
  }
  if (W <= 0 || H <= 0) {
    if (err) *err = _("Invalid image size.");
    return false;
  }

  New(W, H);
  for (size_t i = 0; i < images.size(); ++i) {
    RasterLayer* L = nullptr;
    if (i == 0) {
      L = Layer(0);
      if (L) L->SetName(names[i]);
    } else {
      AddLayer(names[i]);
      L = Layer(static_cast<size_t>(m_active));
    }
    if (!L) continue;
    wxImage& dest = L->Image();
    const wxImage& src = images[i];
    const int lw = std::min(src.GetWidth(), dest.GetWidth());
    const int lh = std::min(src.GetHeight(), dest.GetHeight());
    for (int y = 0; y < lh; ++y) {
      for (int x = 0; x < lw; ++x) {
        dest.SetRGB(x, y, src.GetRed(x, y), src.GetGreen(x, y), src.GetBlue(x, y));
        dest.SetAlpha(x, y, src.HasAlpha() ? src.GetAlpha(x, y) : 255);
      }
    }
  }
  SetActiveLayerIndex(static_cast<int>(images.size() - 1));
  SyncSelectionMaskSize();
  return true;
}

bool Document::ExportFlattened(const wxString& path, int qualityJpeg, wxString* err) const {
  wxImage flat = CompositeImage();
  wxString ext = wxFileName(path).GetExt().Lower();
  wxBitmapType type = wxBITMAP_TYPE_PNG;
  if (ext == "jpg" || ext == "jpeg") type = wxBITMAP_TYPE_JPEG;
  else if (ext == "png")
    type = wxBITMAP_TYPE_PNG;
  else if (ext == "bmp")
    type = wxBITMAP_TYPE_BMP;
  else if (ext == "tiff" || ext == "tif")
    type = wxBITMAP_TYPE_TIFF;
  else if (ext == "gif")
    type = wxBITMAP_TYPE_GIF;

  if (type == wxBITMAP_TYPE_JPEG && flat.HasAlpha()) {
    wxImage rgb(m_width, m_height);
    for (int y = 0; y < m_height; ++y) {
      for (int x = 0; x < m_width; ++x) {
        const unsigned char a = flat.GetAlpha(x, y);
        const unsigned char r = flat.GetRed(x, y);
        const unsigned char g = flat.GetGreen(x, y);
        const unsigned char b = flat.GetBlue(x, y);
        const float af = a / 255.f;
        rgb.SetRGB(x, y, static_cast<unsigned char>(r * af + 255 * (1 - af)),
                   static_cast<unsigned char>(g * af + 255 * (1 - af)),
                   static_cast<unsigned char>(b * af + 255 * (1 - af)));
      }
    }
    flat = rgb;
  }

  if (!flat.SaveFile(path, type)) {
    if (err) *err = "Save failed (unsupported format or IO error).";
    return false;
  }
  (void)qualityJpeg;
  return true;
}

void Document::BlendRasterOnto(wxImage& acc, const RasterLayer& L) const {
  if (!L.MaskEnabled()) {
    BlendSourceOver(acc, L.Image(), L.Opacity(), L.GetBlendMode());
    return;
  }
  wxImage mod = L.Image().Copy();
  if (!mod.HasAlpha()) mod.InitAlpha();
  const wxImage& mk = L.Mask();
  const int w = mod.GetWidth();
  const int h = mod.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int ma = mk.HasAlpha() ? mk.GetAlpha(x, y) : 255;
      const int pa = mod.GetAlpha(x, y);
      mod.SetAlpha(x, y, static_cast<unsigned char>((pa * ma) / 255));
    }
  }
  BlendSourceOver(acc, mod, L.Opacity(), L.GetBlendMode());
}

void Document::BlendSourceOver(wxImage& acc, const wxImage& src, unsigned char layerOpacity,
                               BlendMode mode) {
  const int w = acc.GetWidth();
  const int h = acc.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const unsigned char Sr = src.GetRed(x, y);
      const unsigned char Sg = src.GetGreen(x, y);
      const unsigned char Sb = src.GetBlue(x, y);
      const unsigned char Sa0 = src.HasAlpha() ? src.GetAlpha(x, y) : 255;
      const float Sa =
          (static_cast<float>(Sa0) / 255.f) * (static_cast<float>(layerOpacity) / 255.f);
      const unsigned char Br = acc.GetRed(x, y);
      const unsigned char Bg = acc.GetGreen(x, y);
      const unsigned char Bb = acc.GetBlue(x, y);
      const unsigned char Ba0 = acc.HasAlpha() ? acc.GetAlpha(x, y) : 255;
      const float Ba = static_cast<float>(Ba0) / 255.f;

      float Or, Og, Ob, Oa;
      BlendPixel(Br / 255.f, Bg / 255.f, Bb / 255.f, Ba, Sr / 255.f, Sg / 255.f, Sb / 255.f, Sa,
                 mode, Or, Og, Ob, Oa);

      acc.SetRGB(x, y, static_cast<unsigned char>(Cl01(Or) * 255.f + 0.5f),
                 static_cast<unsigned char>(Cl01(Og) * 255.f + 0.5f),
                 static_cast<unsigned char>(Cl01(Ob) * 255.f + 0.5f));
      acc.SetAlpha(x, y, static_cast<unsigned char>(Cl01(Oa) * 255.f + 0.5f));
    }
  }
}

wxImage Document::CompositeImage() const {
  wxImage out;
  if (m_width <= 0 || m_height <= 0) return out;
  out.Create(m_width, m_height);
  out.InitAlpha();
  unsigned char* a = out.GetAlpha();
  std::fill(a, a + m_width * m_height, 0);

  for (size_t i = 0; i < m_layers.size(); ++i) {
    const RasterLayer* L = m_layers[i].get();
    if (!L->Visible()) continue;
    BlendRasterOnto(out, *L);
  }
  return out;
}

namespace {

constexpr char kProjMagic[] = "IED1";
constexpr uint32_t kProjVersion = 2;

bool WriteU32(wxOutputStream& os, uint32_t v) { return os.Write(&v, 4).LastWrite() == 4; }
bool ReadU32(wxInputStream& is, uint32_t& v) { return is.Read(&v, 4).LastRead() == 4; }
bool WriteI32(wxOutputStream& os, int32_t v) { return os.Write(&v, 4).LastWrite() == 4; }
bool ReadI32(wxInputStream& is, int32_t& v) { return is.Read(&v, 4).LastRead() == 4; }
bool WriteU8(wxOutputStream& os, uint8_t v) { return os.Write(&v, 1).LastWrite() == 1; }
bool ReadU8(wxInputStream& is, uint8_t& v) { return is.Read(&v, 1).LastRead() == 1; }

bool WriteString(wxOutputStream& os, const wxString& s) {
  wxScopedCharBuffer u = s.utf8_str();
  const size_t len = u.length();
  if (len > 0x7f000000) return false;
  if (!WriteU32(os, static_cast<uint32_t>(len))) return false;
  if (len == 0) return true;
  return os.Write(u.data(), len).LastWrite() == len;
}

bool ReadString(wxInputStream& is, wxString& out) {
  uint32_t len = 0;
  if (!ReadU32(is, len)) return false;
  if (len > 64 * 1024 * 1024) return false;
  std::vector<char> buf(len);
  if (len > 0 && is.Read(buf.data(), len).LastRead() != len) return false;
  out = len == 0 ? wxString() : wxString(buf.data(), wxConvUTF8, len);
  return true;
}

bool ImageToPngBytes(const wxImage& img, std::vector<unsigned char>& out) {
  wxImage im = img;
  if (!im.IsOk()) return false;
  if (!im.HasAlpha()) im.InitAlpha();
  wxMemoryOutputStream mos;
  if (!im.SaveFile(mos, wxBITMAP_TYPE_PNG)) return false;
  wxStreamBuffer* sb = mos.GetOutputStreamBuffer();
  const size_t sz = sb->GetBufferSize();
  out.resize(sz);
  if (sz == 0) return true;
  std::memcpy(out.data(), sb->GetBufferStart(), sz);
  return true;
}

bool PngBytesToImage(wxImage& img, const unsigned char* data, size_t len) {
  if (len == 0) return false;
  wxMemoryInputStream mis(data, len);
  return img.LoadFile(mis, wxBITMAP_TYPE_PNG);
}

}  // namespace

bool Document::SaveProjectFile(const wxString& path, wxString* err) const {
  wxFFileOutputStream fos(path);
  if (!fos.IsOk()) {
    if (err) *err = _("Could not write project file.");
    return false;
  }
  return WriteProjectStream(fos, err);
}

bool Document::WriteProjectStream(wxOutputStream& os, wxString* err) const {
  wxBufferedOutputStream bos(os);
  if (bos.Write(kProjMagic, 4).LastWrite() != 4 || !WriteU32(bos, kProjVersion)) {
    if (err) *err = _("Write failed.");
    return false;
  }
  if (!WriteI32(bos, m_width) || !WriteI32(bos, m_height)) return false;
  const int32_t dpiX100 = static_cast<int32_t>(m_dpiX * 100.0 + 0.5);
  const int32_t dpiY100 = static_cast<int32_t>(m_dpiY * 100.0 + 0.5);
  if (!WriteI32(bos, dpiX100) || !WriteI32(bos, dpiY100)) return false;
  if (!WriteU8(bos, static_cast<uint8_t>(m_colorMode))) return false;
  uint8_t z = 0;
  if (!WriteU8(bos, z) || !WriteU8(bos, z) || !WriteU8(bos, z)) return false;
  if (!WriteString(bos, m_author) || !WriteString(bos, m_description)) return false;
  if (!WriteU8(bos, static_cast<uint8_t>(m_selCombine))) return false;
  if (!WriteU8(bos, z) || !WriteU8(bos, z) || !WriteU8(bos, z)) return false;
  if (!WriteI32(bos, m_selFeatherPx) || !WriteI32(bos, m_wandTolerance)) return false;
  if (!WriteU8(bos, m_showGrid ? 1 : 0) || !WriteU8(bos, m_snapToGuides ? 1 : 0) ||
      !WriteU8(bos, m_snapToGrid ? 1 : 0) || !WriteU8(bos, m_showRulers ? 1 : 0))
    return false;
  if (!WriteU32(bos, static_cast<uint32_t>(m_gridSpacing))) return false;
  if (!WriteU32(bos, static_cast<uint32_t>(m_vGuides.size()))) return false;
  for (int gx : m_vGuides) {
    if (!WriteI32(bos, gx)) return false;
  }
  if (!WriteU32(bos, static_cast<uint32_t>(m_hGuides.size()))) return false;
  for (int gy : m_hGuides) {
    if (!WriteI32(bos, gy)) return false;
  }
  if (!WriteU32(bos, static_cast<uint32_t>(m_layers.size()))) return false;
  for (size_t i = 0; i < m_layers.size(); ++i) {
    const RasterLayer* L = m_layers[i].get();
    if (!WriteString(bos, L->Name())) return false;
    if (!WriteU8(bos, L->Opacity())) return false;
    if (!WriteU8(bos, static_cast<uint8_t>(L->GetBlendMode()))) return false;
    if (!WriteU8(bos, L->Visible() ? 1 : 0)) return false;
    if (!WriteU8(bos, L->Locked() ? 1 : 0)) return false;
    if (!WriteU8(bos, L->MaskEnabled() ? 1 : 0)) return false;
    const uint8_t hasMask = L->HasMask() ? 1 : 0;
    if (!WriteU8(bos, hasMask)) return false;
    if (!WriteU8(bos, z) || !WriteU8(bos, z)) return false;
    std::vector<unsigned char> png;
    if (!ImageToPngBytes(L->Image(), png)) {
      if (err) *err = _("Could not encode layer image.");
      return false;
    }
    if (!WriteU32(bos, static_cast<uint32_t>(png.size()))) return false;
    if (!png.empty() && bos.Write(png.data(), png.size()).LastWrite() != png.size()) return false;
    if (hasMask) {
      std::vector<unsigned char> mpng;
      if (!ImageToPngBytes(L->Mask(), mpng)) {
        if (err) *err = _("Could not encode layer mask.");
        return false;
      }
      if (!WriteU32(bos, static_cast<uint32_t>(mpng.size()))) return false;
      if (!mpng.empty() && bos.Write(mpng.data(), mpng.size()).LastWrite() != mpng.size()) return false;
    }
  }
  std::vector<unsigned char> selPng;
  if (m_selectionMask.IsOk() && m_selectionMask.GetWidth() == m_width &&
      m_selectionMask.GetHeight() == m_height) {
    if (!ImageToPngBytes(m_selectionMask, selPng)) {
      if (err) *err = _("Could not encode selection mask.");
      return false;
    }
  }
  if (!WriteU32(bos, static_cast<uint32_t>(selPng.size()))) return false;
  if (!selPng.empty() && bos.Write(selPng.data(), selPng.size()).LastWrite() != selPng.size()) return false;
  if (!WriteI32(bos, static_cast<int32_t>(m_active))) return false;
  return true;
}

bool Document::LoadProjectFile(const wxString& path, wxString* err) {
  wxFFileInputStream fis(path);
  if (!fis.IsOk()) {
    if (err) *err = _("Could not open project file.");
    return false;
  }
  return ReadProjectStream(fis, err);
}

bool Document::SaveProjectToMemory(std::vector<unsigned char>& dest, wxString* err) const {
  wxMemoryOutputStream mos;
  if (!WriteProjectStream(mos, err)) return false;
  wxStreamBuffer* sb = mos.GetOutputStreamBuffer();
  const size_t sz = sb->GetBufferSize();
  dest.resize(sz);
  if (sz > 0) std::memcpy(dest.data(), sb->GetBufferStart(), sz);
  return true;
}

bool Document::LoadProjectFromMemory(const unsigned char* data, size_t len, wxString* err) {
  if (len == 0) {
    if (err) *err = _("Empty project data.");
    return false;
  }
  wxMemoryInputStream mis(data, len);
  return ReadProjectStream(mis, err);
}

bool Document::ReadProjectStream(wxInputStream& raw, wxString* err) {
  wxBufferedInputStream bis(raw);
  char mag[4];
  if (bis.Read(mag, 4).LastRead() != 4 || std::memcmp(mag, kProjMagic, 4) != 0) {
    if (err) *err = _("Not a valid Image Editor project (IED1).");
    return false;
  }
  uint32_t ver = 0;
  if (!ReadU32(bis, ver) || ver != kProjVersion) {
    if (err) *err = _("Unsupported project file version (expected v2).");
    return false;
  }
  int32_t w = 0, h = 0;
  if (!ReadI32(bis, w) || !ReadI32(bis, h) || w < 1 || h < 1 || w > 32000 || h > 32000) {
    if (err) *err = _("Invalid canvas size in project.");
    return false;
  }
  int32_t dpiX100 = 7200, dpiY100 = 7200;
  if (!ReadI32(bis, dpiX100) || !ReadI32(bis, dpiY100)) return false;
  uint8_t cm = 0;
  if (!ReadU8(bis, cm)) return false;
  uint8_t pad[3];
  if (bis.Read(pad, 3).LastRead() != 3) return false;
  wxString author, desc;
  if (!ReadString(bis, author) || !ReadString(bis, desc)) {
    if (err) *err = _("Corrupt project (strings).");
    return false;
  }
  uint8_t sc = 0;
  if (!ReadU8(bis, sc)) return false;
  if (bis.Read(pad, 3).LastRead() != 3) return false;
  int32_t feather = 0, wandTol = 32;
  if (!ReadI32(bis, feather) || !ReadI32(bis, wandTol)) return false;
  uint8_t showG = 0, snapG = 0, snapGr = 0, showR = 1;
  if (!ReadU8(bis, showG) || !ReadU8(bis, snapG) || !ReadU8(bis, snapGr) || !ReadU8(bis, showR)) return false;
  uint32_t gridSp = 8;
  if (!ReadU32(bis, gridSp)) return false;
  uint32_t nv = 0, nh = 0;
  if (!ReadU32(bis, nv) || nv > 10000) return false;
  std::vector<int> vg, hg;
  vg.reserve(nv);
  for (uint32_t i = 0; i < nv; ++i) {
    int32_t gx = 0;
    if (!ReadI32(bis, gx)) return false;
    vg.push_back(gx);
  }
  if (!ReadU32(bis, nh) || nh > 10000) return false;
  hg.reserve(nh);
  for (uint32_t i = 0; i < nh; ++i) {
    int32_t gy = 0;
    if (!ReadI32(bis, gy)) return false;
    hg.push_back(gy);
  }
  uint32_t nLayers = 0;
  if (!ReadU32(bis, nLayers) || nLayers == 0 || nLayers > 10000) {
    if (err) *err = _("Invalid layer count.");
    return false;
  }
  std::vector<std::unique_ptr<RasterLayer>> newLayers;
  newLayers.reserve(nLayers);
  for (uint32_t li = 0; li < nLayers; ++li) {
    wxString name;
    if (!ReadString(bis, name)) return false;
    uint8_t op = 255, blend = 0, vis = 1, lock = 0, maskEn = 0, hasMask = 0;
    if (!ReadU8(bis, op) || !ReadU8(bis, blend) || !ReadU8(bis, vis) || !ReadU8(bis, lock) ||
        !ReadU8(bis, maskEn) || !ReadU8(bis, hasMask))
      return false;
    if (bis.Read(pad, 2).LastRead() != 2) return false;
    uint32_t ilen = 0;
    if (!ReadU32(bis, ilen) || ilen > 200 * 1024 * 1024) return false;
    std::vector<unsigned char> ibuf(ilen);
    if (ilen > 0 && bis.Read(ibuf.data(), ilen).LastRead() != ilen) return false;
    wxImage img;
    if (!PngBytesToImage(img, ibuf.data(), ibuf.size())) {
      if (err) *err = _("Corrupt layer image in project.");
      return false;
    }
    if (img.GetWidth() != w || img.GetHeight() != h) {
      if (err) *err = _("Layer size mismatch in project.");
      return false;
    }
    auto layer = std::make_unique<RasterLayer>(w, h, name);
    layer->Image() = img;
    layer->SetOpacity(op);
    if (blend <= static_cast<uint8_t>(BlendMode::Subtract))
      layer->SetBlendMode(static_cast<BlendMode>(blend));
    layer->SetVisible(vis != 0);
    layer->SetLocked(lock != 0);
    if (hasMask) {
      uint32_t mlen = 0;
      if (!ReadU32(bis, mlen) || mlen > 200 * 1024 * 1024) return false;
      std::vector<unsigned char> mbuf(mlen);
      if (mlen > 0 && bis.Read(mbuf.data(), mlen).LastRead() != mlen) return false;
      wxImage mk;
      if (!PngBytesToImage(mk, mbuf.data(), mbuf.size())) {
        if (err) *err = _("Corrupt layer mask in project.");
        return false;
      }
      if (mk.GetWidth() != w || mk.GetHeight() != h) {
        if (err) *err = _("Mask size mismatch.");
        return false;
      }
      layer->Mask() = mk;
      layer->SetMaskEnabled(maskEn != 0);
    } else {
      layer->ClearMask();
    }
    newLayers.push_back(std::move(layer));
  }
  uint32_t selLen = 0;
  if (!ReadU32(bis, selLen) || selLen > 200 * 1024 * 1024) return false;
  std::vector<unsigned char> sbuf(selLen);
  if (selLen > 0 && bis.Read(sbuf.data(), selLen).LastRead() != selLen) return false;
  int32_t active = 0;
  if (!ReadI32(bis, active)) return false;

  m_width = static_cast<int>(w);
  m_height = static_cast<int>(h);
  m_dpiX = dpiX100 / 100.0;
  m_dpiY = dpiY100 / 100.0;
  m_colorMode = static_cast<ColorMode>(cm);
  m_author = author;
  m_description = desc;
  m_selCombine = static_cast<SelectionCombineMode>(sc);
  m_selFeatherPx = std::max(0, feather);
  m_wandTolerance = std::max(0, std::min(255, wandTol));
  m_showGrid = showG != 0;
  m_snapToGuides = snapG != 0;
  m_snapToGrid = snapGr != 0;
  m_showRulers = showR != 0;
  m_gridSpacing = static_cast<int>(std::max(2u, gridSp));
  m_vGuides.clear();
  m_hGuides.clear();
  for (int x : vg) {
    if (x >= 0 && x < m_width) m_vGuides.push_back(x);
  }
  for (int y : hg) {
    if (y >= 0 && y < m_height) m_hGuides.push_back(y);
  }
  m_layers = std::move(newLayers);
  if (active < 0 || active >= static_cast<int>(m_layers.size())) active = 0;
  m_active = active;
  if (selLen > 0) {
    wxImage sm;
    if (PngBytesToImage(sm, sbuf.data(), sbuf.size()) && sm.GetWidth() == m_width &&
        sm.GetHeight() == m_height)
      m_selectionMask = sm;
    else
      SyncSelectionMaskSize();
  } else
    SyncSelectionMaskSize();
  return true;
}
