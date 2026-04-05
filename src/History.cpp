#include "History.h"

#include "Document.h"
#include "Layer.h"

#include <utility>

namespace {

class LayerImageCommand : public ICommand {
 public:
  LayerImageCommand(int layerIndex, wxImage before, wxImage after, wxString description)
      : m_layer(layerIndex),
        m_before(std::move(before)),
        m_after(std::move(after)),
        m_desc(std::move(description)) {}

  void Undo(Document& doc) override {
    RasterLayer* L = doc.Layer(static_cast<size_t>(m_layer));
    if (L) L->Image() = m_before.Copy();
  }

  void Redo(Document& doc) override {
    RasterLayer* L = doc.Layer(static_cast<size_t>(m_layer));
    if (L) L->Image() = m_after.Copy();
  }

  wxString Description() const override { return m_desc; }

 private:
  int m_layer;
  wxImage m_before;
  wxImage m_after;
  wxString m_desc;
};

class LayerMaskCommand : public ICommand {
 public:
  LayerMaskCommand(int layerIndex, wxImage before, wxImage after, wxString description)
      : m_layer(layerIndex),
        m_before(std::move(before)),
        m_after(std::move(after)),
        m_desc(std::move(description)) {}

  void Undo(Document& doc) override {
    RasterLayer* L = doc.Layer(static_cast<size_t>(m_layer));
    if (!L) return;
    if (!m_before.IsOk())
      L->ClearMask();
    else {
      L->Mask() = m_before.Copy();
      L->SetMaskEnabled(true);
    }
  }

  void Redo(Document& doc) override {
    RasterLayer* L = doc.Layer(static_cast<size_t>(m_layer));
    if (!L) return;
    if (!m_after.IsOk())
      L->ClearMask();
    else {
      L->Mask() = m_after.Copy();
      L->SetMaskEnabled(true);
    }
  }

  wxString Description() const override { return m_desc; }

 private:
  int m_layer;
  wxImage m_before;
  wxImage m_after;
  wxString m_desc;
};

class LayerReorderCommand : public ICommand {
 public:
  LayerReorderCommand(int from, int to, wxString description)
      : m_from(from), m_to(to), m_desc(std::move(description)) {}

  void Undo(Document& doc) override {
    doc.MoveLayer(static_cast<size_t>(m_to), static_cast<size_t>(m_from));
  }

  void Redo(Document& doc) override {
    doc.MoveLayer(static_cast<size_t>(m_from), static_cast<size_t>(m_to));
  }

  wxString Description() const override { return m_desc; }

 private:
  int m_from;
  int m_to;
  wxString m_desc;
};

}  // namespace

void History::Clear() {
  m_undo.clear();
  m_redo.clear();
}

void History::PushApplied(std::unique_ptr<ICommand> cmd) {
  if (!cmd) return;
  m_undo.push_back(std::move(cmd));
  m_redo.clear();
  while (m_undo.size() > kMaxUndo) m_undo.erase(m_undo.begin());
}

void History::Undo(Document& doc) {
  if (m_undo.empty()) return;
  std::unique_ptr<ICommand> cmd = std::move(m_undo.back());
  m_undo.pop_back();
  cmd->Undo(doc);
  m_redo.push_back(std::move(cmd));
}

void History::Redo(Document& doc) {
  if (m_redo.empty()) return;
  std::unique_ptr<ICommand> cmd = std::move(m_redo.back());
  m_redo.pop_back();
  cmd->Redo(doc);
  m_undo.push_back(std::move(cmd));
}

wxString History::UndoDescription() const {
  if (m_undo.empty()) return {};
  return m_undo.back()->Description();
}

wxString History::RedoDescription() const {
  if (m_redo.empty()) return {};
  return m_redo.back()->Description();
}

void History::AppendUndoDescriptions(wxArrayString& lines) const {
  for (auto it = m_undo.rbegin(); it != m_undo.rend(); ++it) lines.Add((*it)->Description());
}

std::unique_ptr<ICommand> MakeLayerImageCommand(int layerIndex, wxImage before, wxImage after,
                                                wxString description) {
  return std::make_unique<LayerImageCommand>(layerIndex, std::move(before), std::move(after),
                                             std::move(description));
}

std::unique_ptr<ICommand> MakeLayerMaskCommand(int layerIndex, wxImage before, wxImage after,
                                               wxString description) {
  return std::make_unique<LayerMaskCommand>(layerIndex, std::move(before), std::move(after),
                                            std::move(description));
}

std::unique_ptr<ICommand> MakeLayerReorderCommand(int from, int to, wxString description) {
  return std::make_unique<LayerReorderCommand>(from, to, std::move(description));
}
