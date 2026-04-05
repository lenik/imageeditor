#pragma once

#include <memory>
#include <vector>
#include <wx/arrstr.h>
#include <wx/image.h>
#include <wx/string.h>

class Document;

class ICommand {
 public:
  virtual ~ICommand() = default;
  virtual void Undo(Document& doc) = 0;
  virtual void Redo(Document& doc) = 0;
  virtual wxString Description() const = 0;
};

class History {
 public:
  void Clear();
  void PushApplied(std::unique_ptr<ICommand> cmd);
  void Undo(Document& doc);
  void Redo(Document& doc);
  bool CanUndo() const { return !m_undo.empty(); }
  bool CanRedo() const { return !m_redo.empty(); }
  wxString UndoDescription() const;
  wxString RedoDescription() const;
  void AppendUndoDescriptions(wxArrayString& lines) const;

 private:
  static constexpr size_t kMaxUndo = 100;
  std::vector<std::unique_ptr<ICommand>> m_undo;
  std::vector<std::unique_ptr<ICommand>> m_redo;
};

std::unique_ptr<ICommand> MakeLayerImageCommand(int layerIndex, wxImage before, wxImage after,
                                                wxString description);

std::unique_ptr<ICommand> MakeLayerMaskCommand(int layerIndex, wxImage before, wxImage after,
                                               wxString description);

std::unique_ptr<ICommand> MakeLayerReorderCommand(int from, int to, wxString description);
