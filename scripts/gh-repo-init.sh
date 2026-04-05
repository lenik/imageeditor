#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

# Short text shown in GitHub “About” / repository description
readonly GH_DESCRIPTION="wxWidgets layered raster editor: layers, masks, .ied projects, filters, selection tools — Meson, C++17, PRD-style workflow."

REPO_NAME="${GITHUB_REPO_NAME:-imageeditor}"

if git remote get-url origin >/dev/null 2>&1; then
  echo "git remote 'origin' already exists."
  echo "To update only the GitHub About description, run:"
  echo "  gh repo edit --description $(printf '%q' "$GH_DESCRIPTION")"
  exit 1
fi

gh repo create "$REPO_NAME" --public --source=. --remote=origin \
  --description "$GH_DESCRIPTION" --push

FULL="$(gh repo view --json nameWithOwner -q .nameWithOwner)"
gh repo edit "$FULL" \
  --add-topic wxwidgets \
  --add-topic meson \
  --add-topic cpp \
  --add-topic image-editor

echo "Created and pushed: https://github.com/$FULL"
