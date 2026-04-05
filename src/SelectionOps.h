#pragma once

#include "EditorTypes.h"

#include <vector>
#include <wx/gdicmn.h>
#include <wx/image.h>

namespace SelectionOps {

wxImage CreateMask(int w, int h);
void Clear(wxImage& mask);
wxRect BoundingRect(const wxImage& mask, unsigned char thresh = 1);

void Combine(wxImage& acc, const wxImage& incoming, SelectionCombineMode mode);
void Feather(wxImage& mask, int radiusPx);

void ApplyRect(wxImage& mask, const wxRect& r, bool ellipse, SelectionCombineMode mode, int featherPx);
void ApplyPolygon(wxImage& mask, const std::vector<wxPoint>& pts, SelectionCombineMode mode, int featherPx);
void ApplyPolylineClosed(wxImage& mask, const std::vector<wxPoint>& pts, SelectionCombineMode mode, int featherPx);

bool Flood(const wxImage& rgbSource, wxImage& mask, int x, int y, int tolerance, SelectionCombineMode mode,
           int featherPx);

}  // namespace SelectionOps
