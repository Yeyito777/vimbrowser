// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/bookmarks/bookmark_editor_view.h"

#include <algorithm>
#include <set>
#include <string>

#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/views/controls/menu/menu_runner.h"

#if !BUILDFLAG(IS_MAC)
#include "ui/aura/window.h"
#endif  // !BUILDFLAG(IS_MAC)

using bookmarks::BookmarkModel;
using bookmarks::BookmarkNode;

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// vimbrowser: gutted (BookmarkEditorView::BookmarkEditorView is never constructed).

BookmarkEditorView::~BookmarkEditorView() {
  NOTREACHED();
}

bool BookmarkEditorView::IsBookmarkFolderSelected() const {
  return {};
}

bool BookmarkEditorView::IsDialogButtonEnabled(
    ui::mojom::DialogButton button) const {
  return {};
}

gfx::Size BookmarkEditorView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return {};
}

void BookmarkEditorView::OnTreeViewSelectionChanged(
    views::TreeView* tree_view) {}

bool BookmarkEditorView::CanEdit(views::TreeView* tree_view,
                                 ui::TreeModelNode* node) {
  return {};
}

bool BookmarkEditorView::CanEdit(ui::TreeModelNode* node) const {
  return {};
}

void BookmarkEditorView::ContentsChanged(views::Textfield* sender,
                                         const std::u16string& new_contents) {}

bool BookmarkEditorView::HandleKeyEvent(views::Textfield* sender,
                                        const ui::KeyEvent& key_event) {
  return {};
}

bool BookmarkEditorView::IsCommandIdChecked(int command_id) const {
  return {};
}

void BookmarkEditorView::OnBeforePaste(
    views::Textfield* sender,
    base::OnceCallback<void(std::optional<std::u16string>)> callback) {}

void BookmarkEditorView::OnReadTextForBeforePaste(
    base::OnceCallback<void(std::optional<std::u16string>)> callback,
    std::u16string text) {}

bool BookmarkEditorView::IsCommandIdEnabled(int command_id) const {
  return {};
}

bool BookmarkEditorView::GetAcceleratorForCommandId(
    int command_id,
    ui::Accelerator* accelerator) const {
  return {};
}

void BookmarkEditorView::ExecuteCommand(int command_id, int event_flags) {}

void BookmarkEditorView::Show(gfx::NativeWindow parent) {}

void BookmarkEditorView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {}

bool BookmarkEditorView::IsNewFolderButtonEnabledForTesting() const {
  return {};
}

void BookmarkEditorView::BookmarkNodeMoved(const BookmarkNode* old_parent,
                                           size_t old_index,
                                           const BookmarkNode* new_parent,
                                           size_t new_index) {}

void BookmarkEditorView::BookmarkNodeAdded(const BookmarkNode* parent,
                                           size_t index,
                                           bool added_by_user) {}

void BookmarkEditorView::BookmarkNodeRemoved(const BookmarkNode* parent,
                                             size_t index,
                                             const BookmarkNode* node,
                                             const std::set<GURL>& removed_urls,
                                             const base::Location& location) {}

void BookmarkEditorView::BookmarkNodeChanged(
    const bookmarks::BookmarkNode* node) {}

void BookmarkEditorView::BookmarkAllUserNodesRemoved(
    const std::set<GURL>& removed_urls,
    const base::Location& location) {}

void BookmarkEditorView::BookmarkNodeChildrenReordered(
    const BookmarkNode* node) {}

void BookmarkEditorView::Init() {}

void BookmarkEditorView::Reset() {}

GURL BookmarkEditorView::GetInputURL() const {
  return {};
}

void BookmarkEditorView::UserInputChanged() {}

void BookmarkEditorView::NewFolderButtonPressed() {}

void BookmarkEditorView::NewFolder(EditorNode* parent) {}

BookmarkEditorView::EditorNode* BookmarkEditorView::AddNewFolder(
    EditorNode* parent) {
  return {};
}

void BookmarkEditorView::AddLabels() {}

void BookmarkEditorView::ExpandAndSelect() {}

std::unique_ptr<BookmarkEditorView::EditorNode>
BookmarkEditorView::CreateRootNode() {
  return {};
}

void BookmarkEditorView::CreateNodes(const BookmarkNode* bb_node,
                                     BookmarkEditorView::EditorNode* b_node) {}

BookmarkEditorView::EditorNode* BookmarkEditorView::FindNodeWithID(
    BookmarkEditorView::EditorNode* node,
    int64_t id) {
  return {};
}

void BookmarkEditorView::ApplyEdits(EditorNode* parent) {}

void BookmarkEditorView::ApplyNameChangesAndCreateNewFolders(
    const BookmarkNode* target_node,
    BookmarkEditorView::EditorNode* source_node,
    BookmarkEditorView::EditorNode* parent_source_node,
    const BookmarkNode** parent_target_node) {}

void BookmarkEditorView::UpdateExpandedNodes(
    EditorNode* editor_node,
    BookmarkExpandedStateTracker::Nodes* expanded_nodes) {}

ui::SimpleMenuModel* BookmarkEditorView::GetMenuModel() {
  return {};
}

void BookmarkEditorView::ExecuteCommandDelete(
    base::OnceCallback<bool(const bookmarks::BookmarkNode* node)>
        non_empty_folder_confirmation_cb) {}

void BookmarkEditorView::EditorTreeModel::SetTitle(
    ui::TreeModelNode* node,
    const std::u16string& title) {}

BEGIN_METADATA(BookmarkEditorView)
ADD_READONLY_PROPERTY_METADATA(GURL, InputURL)
END_METADATA

