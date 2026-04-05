#pragma once

#include <wx/colour.h>
#include <wx/image.h>

namespace PixOps {

void ApplyBrightnessContrast(wxImage& io, float brightness, float contrast);
void ApplyLevels(wxImage& io, float inBlack, float inWhite, float gamma, float outBlack, float outWhite);
void ApplyHueSaturation(wxImage& io, float hueShiftDeg, float satMul, float lightMul);
void ApplyExposure(wxImage& io, float stops);
void Desaturate(wxImage& io);

void GaussianBlur(wxImage& io, int radius);
void MotionBlur(wxImage& io, int length, float angleDeg);
void RadialBlurApprox(wxImage& io, int strength);
void UnsharpMask(wxImage& io, int radius, float amount, float threshold);
void AddNoise(wxImage& io, float amount);
void ReduceNoiseApprox(wxImage& io, int radius);
void Emboss(wxImage& io);
void EdgeDetect(wxImage& io);
void OilPaintApprox(wxImage& io, int radius);

/// Piecewise-linear master curve through (0,0), (64,*), (128,*), (192,*), (255,255); lut[i] = output for input i.
void BuildToneCurveLut(int outAt64, int outAt128, int outAt192, unsigned char lutOut[256]);
void ApplyRgbMasterLut(wxImage& io, const unsigned char lut[256]);

/// direction: 0 = horizontal, 1 = vertical, 2 = diagonal. If selMask matches layer size, blend by mask alpha; else full cover.
void ApplyLinearGradient(wxImage& layer, const wxColour& c0, const wxColour& c1, int direction,
                         const wxImage* selMask);
void ApplyRgbBias(wxImage& io, int dr, int dg, int db);

}  // namespace PixOps
