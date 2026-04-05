#include "PixOps.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace PixOps {

namespace {

inline float Cl01(float x) { return std::max(0.f, std::min(1.f, x)); }

inline unsigned char SampleClamp(const wxImage& img, int x, int y, int c) {
  const int w = img.GetWidth();
  const int h = img.GetHeight();
  x = std::max(0, std::min(w - 1, x));
  y = std::max(0, std::min(h - 1, y));
  if (c == 0) return img.GetRed(x, y);
  if (c == 1) return img.GetGreen(x, y);
  return img.GetBlue(x, y);
}

}  // namespace

void ApplyBrightnessContrast(wxImage& io, float brightness, float contrast) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  const float b = brightness * 64.f;
  const float c = std::max(0.f, contrast + 1.f);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      auto adj = [&](unsigned char v) {
        float t = static_cast<float>(v);
        t = (t - 128.f) * c + 128.f + b;
        return static_cast<unsigned char>(Cl01(t / 255.f) * 255.f + 0.5f);
      };
      io.SetRGB(x, y, adj(io.GetRed(x, y)), adj(io.GetGreen(x, y)), adj(io.GetBlue(x, y)));
    }
  }
}

void ApplyLevels(wxImage& io, float inBlack, float inWhite, float gamma, float outBlack, float outWhite) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  const float ib = Cl01(inBlack);
  const float iw = std::max(ib + 1e-4f, Cl01(inWhite));
  const float g = std::max(0.1f, gamma);
  const float ob = Cl01(outBlack) * 255.f;
  const float ow = Cl01(outWhite) * 255.f;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float r = io.GetRed(x, y) / 255.f;
      float gch = io.GetGreen(x, y) / 255.f;
      float b = io.GetBlue(x, y) / 255.f;
      auto map = [&](float v) {
        v = (v - ib) / (iw - ib);
        v = Cl01(v);
        v = std::pow(v, 1.f / g);
        return ob + v * (ow - ob);
      };
      io.SetRGB(x, y, static_cast<unsigned char>(map(r)), static_cast<unsigned char>(map(gch)),
                static_cast<unsigned char>(map(b)));
    }
  }
}

void ApplyHueSaturation(wxImage& io, float hueShiftDeg, float satMul, float lightMul) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float r = io.GetRed(x, y) / 255.f;
      float g = io.GetGreen(x, y) / 255.f;
      float b = io.GetBlue(x, y) / 255.f;
      float maxv = std::max({r, g, b});
      float minv = std::min({r, g, b});
      float l = (maxv + minv) * 0.5f;
      float s = (maxv <= minv + 1e-6f) ? 0.f : (maxv - minv) / (1.f - std::fabs(2.f * l - 1.f) + 1e-6f);
      s = Cl01(s * satMul);
      l = Cl01(l * lightMul);
      float hue = 0.f;
      if (maxv > minv + 1e-6f) {
        if (maxv == r) hue = 60.f * (g - b) / (maxv - minv + 1e-6f);
        else if (maxv == g)
          hue = 60.f * (2.f + (b - r) / (maxv - minv + 1e-6f));
        else
          hue = 60.f * (4.f + (r - g) / (maxv - minv + 1e-6f));
      }
      hue += hueShiftDeg;
      while (hue < 0.f) hue += 360.f;
      while (hue >= 360.f) hue -= 360.f;
      const float c = (1.f - std::fabs(2.f * l - 1.f)) * s;
      const float x_ = c * (1.f - std::fabs(std::fmod(hue / 60.f, 2.f) - 1.f));
      float rp = 0, gp = 0, bp = 0;
      if (hue < 60) {
        rp = c;
        gp = x_;
      } else if (hue < 120) {
        rp = x_;
        gp = c;
      } else if (hue < 180) {
        gp = c;
        bp = x_;
      } else if (hue < 240) {
        gp = x_;
        bp = c;
      } else if (hue < 300) {
        rp = x_;
        bp = c;
      } else {
        rp = c;
        bp = x_;
      }
      const float m = l - c * 0.5f;
      io.SetRGB(x, y, static_cast<unsigned char>(Cl01(rp + m) * 255.f + 0.5f),
                static_cast<unsigned char>(Cl01(gp + m) * 255.f + 0.5f),
                static_cast<unsigned char>(Cl01(bp + m) * 255.f + 0.5f));
    }
  }
}

void ApplyExposure(wxImage& io, float stops) {
  if (!io.IsOk()) return;
  const float m = std::pow(2.f, stops);
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      io.SetRGB(x, y, static_cast<unsigned char>(Cl01(io.GetRed(x, y) / 255.f * m) * 255.f + 0.5f),
                static_cast<unsigned char>(Cl01(io.GetGreen(x, y) / 255.f * m) * 255.f + 0.5f),
                static_cast<unsigned char>(Cl01(io.GetBlue(x, y) / 255.f * m) * 255.f + 0.5f));
    }
  }
}

void Desaturate(wxImage& io) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int v = static_cast<int>(
          0.299f * io.GetRed(x, y) + 0.587f * io.GetGreen(x, y) + 0.114f * io.GetBlue(x, y));
      io.SetRGB(x, y, v, v, v);
    }
  }
}

void GaussianBlur(wxImage& io, int radius) {
  if (!io.IsOk() || radius <= 0) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  wxImage tmp = io.Copy();
  const int r = std::min(radius, 32);
  std::vector<float> kern(2 * r + 1);
  float sum = 0.f;
  const float sigma = std::max(0.5f, static_cast<float>(r) * 0.5f);
  for (int i = -r; i <= r; ++i) {
    kern[static_cast<size_t>(i + r)] = std::exp(-(i * i) / (2.f * sigma * sigma));
    sum += kern[static_cast<size_t>(i + r)];
  }
  for (float& k : kern) k /= sum;
  auto blurH = [&]() {
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        float rr = 0, gg = 0, bb = 0;
        for (int i = -r; i <= r; ++i) {
          const int xx = std::max(0, std::min(w - 1, x + i));
          const float k = kern[static_cast<size_t>(i + r)];
          rr += io.GetRed(xx, y) * k;
          gg += io.GetGreen(xx, y) * k;
          bb += io.GetBlue(xx, y) * k;
        }
        tmp.SetRGB(x, y, static_cast<unsigned char>(rr + 0.5f), static_cast<unsigned char>(gg + 0.5f),
                   static_cast<unsigned char>(bb + 0.5f));
        if (io.HasAlpha()) tmp.SetAlpha(x, y, io.GetAlpha(x, y));
      }
    }
  };
  blurH();
  io = tmp;
  tmp = io.Copy();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float rr = 0, gg = 0, bb = 0;
      for (int i = -r; i <= r; ++i) {
        const int yy = std::max(0, std::min(h - 1, y + i));
        const float k = kern[static_cast<size_t>(i + r)];
        rr += io.GetRed(x, yy) * k;
        gg += io.GetGreen(x, yy) * k;
        bb += io.GetBlue(x, yy) * k;
      }
      tmp.SetRGB(x, y, static_cast<unsigned char>(rr + 0.5f), static_cast<unsigned char>(gg + 0.5f),
                 static_cast<unsigned char>(bb + 0.5f));
      if (io.HasAlpha()) tmp.SetAlpha(x, y, io.GetAlpha(x, y));
    }
  }
  io = tmp;
}

void MotionBlur(wxImage& io, int length, float angleDeg) {
  if (!io.IsOk() || length < 2) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  const float rad = angleDeg * 3.14159265f / 180.f;
  const float dx = std::cos(rad);
  const float dy = std::sin(rad);
  wxImage acc = io.Copy();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float r = 0, g = 0, b = 0, a = 0;
      int cnt = 0;
      for (int s = -length / 2; s <= length / 2; ++s) {
        const int sx = static_cast<int>(x + dx * s + 0.5f);
        const int sy = static_cast<int>(y + dy * s + 0.5f);
        if (sx >= 0 && sy >= 0 && sx < w && sy < h) {
          r += io.GetRed(sx, sy);
          g += io.GetGreen(sx, sy);
          b += io.GetBlue(sx, sy);
          a += io.HasAlpha() ? io.GetAlpha(sx, sy) : 255;
          ++cnt;
        }
      }
      if (cnt > 0) {
        acc.SetRGB(x, y, static_cast<unsigned char>(r / cnt), static_cast<unsigned char>(g / cnt),
                   static_cast<unsigned char>(b / cnt));
        if (io.HasAlpha()) acc.SetAlpha(x, y, static_cast<unsigned char>(a / cnt));
      }
    }
  }
  io = acc;
}

void RadialBlurApprox(wxImage& io, int strength) {
  MotionBlur(io, std::max(3, strength * 2), 0.f);
  MotionBlur(io, std::max(3, strength * 2), 90.f);
}

void UnsharpMask(wxImage& io, int radius, float amount, float threshold) {
  if (!io.IsOk()) return;
  wxImage blur = io.Copy();
  GaussianBlur(blur, std::max(1, radius));
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float r = io.GetRed(x, y) + amount * (io.GetRed(x, y) - blur.GetRed(x, y));
      float g = io.GetGreen(x, y) + amount * (io.GetGreen(x, y) - blur.GetGreen(x, y));
      float b = io.GetBlue(x, y) + amount * (io.GetBlue(x, y) - blur.GetBlue(x, y));
      if (std::fabs(r - io.GetRed(x, y)) < threshold) r = io.GetRed(x, y);
      if (std::fabs(g - io.GetGreen(x, y)) < threshold) g = io.GetGreen(x, y);
      if (std::fabs(b - io.GetBlue(x, y)) < threshold) b = io.GetBlue(x, y);
      io.SetRGB(x, y, static_cast<unsigned char>(Cl01(r / 255.f) * 255.f + 0.5f),
                static_cast<unsigned char>(Cl01(g / 255.f) * 255.f + 0.5f),
                static_cast<unsigned char>(Cl01(b / 255.f) * 255.f + 0.5f));
    }
  }
}

void AddNoise(wxImage& io, float amount) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  const int amp = static_cast<int>(amount * 40.f);
  if (amp <= 0) return;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int n = (rand() % (2 * amp + 1)) - amp;
      io.SetRGB(x, y, static_cast<unsigned char>(std::max(0, std::min(255, io.GetRed(x, y) + n))),
                static_cast<unsigned char>(std::max(0, std::min(255, io.GetGreen(x, y) + n))),
                static_cast<unsigned char>(std::max(0, std::min(255, io.GetBlue(x, y) + n))));
    }
  }
}

void ReduceNoiseApprox(wxImage& io, int radius) { GaussianBlur(io, std::max(1, radius / 2)); }

void Emboss(wxImage& io) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  wxImage out = io.Copy();
  for (int y = 1; y < h - 1; ++y) {
    for (int x = 1; x < w - 1; ++x) {
      const int v = io.GetRed(x - 1, y - 1) - io.GetRed(x + 1, y + 1) + 128;
      const unsigned char c = static_cast<unsigned char>(std::max(0, std::min(255, v)));
      out.SetRGB(x, y, c, c, c);
    }
  }
  io = out;
}

void EdgeDetect(wxImage& io) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  wxImage out = io.Copy();
  for (int y = 1; y < h - 1; ++y) {
    for (int x = 1; x < w - 1; ++x) {
      const int gx = -io.GetRed(x - 1, y - 1) + io.GetRed(x + 1, y - 1) - 2 * io.GetRed(x - 1, y) +
                     2 * io.GetRed(x + 1, y) - io.GetRed(x - 1, y + 1) + io.GetRed(x + 1, y + 1);
      const int gy = -io.GetRed(x - 1, y - 1) - 2 * io.GetRed(x, y - 1) - io.GetRed(x + 1, y - 1) +
                     io.GetRed(x - 1, y + 1) + 2 * io.GetRed(x, y + 1) + io.GetRed(x + 1, y + 1);
      const int m = static_cast<int>(std::min(255.f, std::sqrt(float(gx * gx + gy * gy))));
      out.SetRGB(x, y, m, m, m);
    }
  }
  io = out;
}

void OilPaintApprox(wxImage& io, int radius) {
  GaussianBlur(io, std::max(1, radius));
  ApplyBrightnessContrast(io, 0.05f, 0.1f);
}

void BuildToneCurveLut(int outAt64, int outAt128, int outAt192, unsigned char lutOut[256]) {
  int y1 = std::max(0, std::min(255, outAt64));
  int y2 = std::max(y1, std::min(255, outAt128));
  int y3 = std::max(y2, std::min(255, outAt192));
  const int xs[5] = {0, 64, 128, 192, 255};
  const int ys[5] = {0, y1, y2, y3, 255};
  for (int i = 0; i < 256; ++i) {
    int k = 0;
    while (k < 4 && i > xs[k + 1]) ++k;
    const int x0 = xs[k];
    const int x1 = xs[k + 1];
    const int a = ys[k];
    const int b = ys[k + 1];
    const float t = (x1 == x0) ? 0.f : static_cast<float>(i - x0) / static_cast<float>(x1 - x0);
    lutOut[i] = static_cast<unsigned char>(a + t * static_cast<float>(b - a) + 0.5f);
  }
}

void ApplyRgbMasterLut(wxImage& io, const unsigned char lut[256]) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      io.SetRGB(x, y, lut[io.GetRed(x, y)], lut[io.GetGreen(x, y)], lut[io.GetBlue(x, y)]);
    }
  }
}

void ApplyLinearGradient(wxImage& layer, const wxColour& c0, const wxColour& c1, int direction,
                         const wxImage* selMask) {
  if (!layer.IsOk()) return;
  const int w = layer.GetWidth();
  const int h = layer.GetHeight();
  if (!layer.HasAlpha()) layer.InitAlpha();
  const bool useMask =
      selMask && selMask->IsOk() && selMask->GetWidth() == w && selMask->GetHeight() == h;
  const auto lerp = [](float t, unsigned char a, unsigned char b) {
    return static_cast<unsigned char>(a + t * static_cast<float>(static_cast<int>(b) - static_cast<int>(a)) +
                                      0.5f);
  };
  const float rw = w > 1 ? static_cast<float>(w - 1) : 1.f;
  const float rh = h > 1 ? static_cast<float>(h - 1) : 1.f;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float t = 0.f;
      if (direction == 0)
        t = static_cast<float>(x) / rw;
      else if (direction == 1)
        t = static_cast<float>(y) / rh;
      else
        t = 0.5f * (static_cast<float>(x) / rw + static_cast<float>(y) / rh);
      if (t < 0.f) t = 0.f;
      if (t > 1.f) t = 1.f;
      const unsigned char nr = lerp(t, c0.Red(), c1.Red());
      const unsigned char ng = lerp(t, c0.Green(), c1.Green());
      const unsigned char nb = lerp(t, c0.Blue(), c1.Blue());
      float cov = 1.f;
      if (useMask) cov = static_cast<float>(selMask->GetAlpha(x, y)) / 255.f;
      if (cov <= 0.f) continue;
      const unsigned char or_ = layer.GetRed(x, y);
      const unsigned char og = layer.GetGreen(x, y);
      const unsigned char ob = layer.GetBlue(x, y);
      const float fr = or_ * (1.f - cov) + static_cast<float>(nr) * cov;
      const float fg = og * (1.f - cov) + static_cast<float>(ng) * cov;
      const float fb = ob * (1.f - cov) + static_cast<float>(nb) * cov;
      layer.SetRGB(x, y, static_cast<unsigned char>(fr + 0.5f), static_cast<unsigned char>(fg + 0.5f),
                   static_cast<unsigned char>(fb + 0.5f));
    }
  }
}

void ApplyRgbBias(wxImage& io, int dr, int dg, int db) {
  if (!io.IsOk()) return;
  const int w = io.GetWidth();
  const int h = io.GetHeight();
  const auto add = [](unsigned char v, int d) {
    return static_cast<unsigned char>(std::max(0, std::min(255, static_cast<int>(v) + d)));
  };
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      io.SetRGB(x, y, add(io.GetRed(x, y), dr), add(io.GetGreen(x, y), dg), add(io.GetBlue(x, y), db));
    }
  }
}

}  // namespace PixOps
