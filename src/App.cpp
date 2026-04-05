#include "App.h"

#include "MainFrame.h"

#include <wx/arrstr.h>
#include <wx/filename.h>
#include <wx/image.h>

wxIMPLEMENT_APP(ImageEditorApp);

bool ImageEditorApp::OnInit() {
  if (!wxApp::OnInit()) return false;
  wxInitAllImageHandlers();
  SetAppName("ImageEditor");

  wxArrayString files;
  for (int i = 1; i < argc; ++i) {
    wxString path(argv[i]);
    if (wxFileName::FileExists(path)) files.Add(path);
  }

  auto* frame = new MainFrame();
  if (!files.IsEmpty()) frame->OpenPaths(files);
  frame->Show();
  return true;
}
