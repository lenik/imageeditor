#pragma once

#include <wx/string.h>

enum class ColorMode { RGB, Grayscale, Indexed };

enum class BlendMode {
  Normal,
  Multiply,
  Screen,
  Overlay,
  SoftLight,
  HardLight,
  ColorDodge,
  ColorBurn,
  Difference,
  Addition,
  Subtract
};

enum class SelectionCombineMode { New, Add, Subtract, Intersect };

enum class EyedropperSampleMode { Point, Average3x3, Average5x5 };

enum class ToolId {
  Move,
  RectSelect,
  EllipseSelect,
  Brush,
  Pencil,
  Eraser,
  Eyedropper,
  Crop,
  Line,
  Text,
  Lasso,
  PolygonLasso,
  MagicWand,
  QuickSelect,
  ShapeRect,
  ShapeEllipse,
  CloneStamp,
  HealingBrush,
  Smudge,
  BlurTool,
  SharpenTool,
};

inline int ToolIdLastIndex() { return static_cast<int>(ToolId::SharpenTool); }

inline wxString BlendModeLabel(BlendMode m) {
  switch (m) {
    case BlendMode::Normal:
      return "Normal";
    case BlendMode::Multiply:
      return "Multiply";
    case BlendMode::Screen:
      return "Screen";
    case BlendMode::Overlay:
      return "Overlay";
    case BlendMode::SoftLight:
      return "Soft Light";
    case BlendMode::HardLight:
      return "Hard Light";
    case BlendMode::ColorDodge:
      return "Color Dodge";
    case BlendMode::ColorBurn:
      return "Color Burn";
    case BlendMode::Difference:
      return "Difference";
    case BlendMode::Addition:
      return "Addition";
    case BlendMode::Subtract:
      return "Subtract";
  }
  return "Normal";
}
