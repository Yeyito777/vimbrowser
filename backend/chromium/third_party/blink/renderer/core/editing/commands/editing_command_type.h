// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_EDITING_COMMANDS_EDITING_COMMAND_TYPE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_EDITING_COMMANDS_EDITING_COMMAND_TYPE_H_

namespace blink {

// The value less one is the command's index in kEditorCommands in
// editor_command.cc, so both must have the same order.
enum class EditingCommandType {
  kInvalid = 0,
  kAlignJustified,
  kAlignLeft,
  kAlignRight,
  kBackColor,
  kBackwardDelete,
  kBold,
  kCopy,
  kCreateLink,
  kCut,
  kDefaultParagraphSeparator,
  kDelete,
  kDeleteBackward,
  kDeleteBackwardByDecomposingPreviousCharacter,
  kDeleteForward,
  kDeleteToBeginningOfLine,
  kDeleteToBeginningOfParagraph,
  kDeleteToEndOfLine,
  kDeleteToEndOfParagraph,
  kDeleteToMark,
  kDeleteWordBackward,
  kDeleteWordForward,
  kFindString,
  kFontName,
  kFontSize,
  kFontSizeDelta,
  kForeColor,
  kFormatBlock,
  kForwardDelete,
  kHiliteColor,
  kIndent,
  kInsertBacktab,
  kInsertHTML,
  kInsertHorizontalRule,
  kInsertImage,
  kInsertLineBreak,
  kInsertNewline,
  kInsertNewlineInQuotedContent,
  kInsertOrderedList,
  kInsertParagraph,
  kInsertTab,
  kInsertText,
  kInsertUnorderedList,
  kItalic,
  kJustifyCenter,
  kJustifyFull,
  kJustifyLeft,
  kJustifyNone,
  kJustifyRight,
  kMakeTextWritingDirectionLeftToRight,
  kMakeTextWritingDirectionNatural,
  kMakeTextWritingDirectionRightToLeft,
  kMoveBackward,
  kMoveBackwardAndModifySelection,
  kMoveDown,
  kMoveDownAndModifySelection,
  kMoveForward,
  kMoveForwardAndModifySelection,
  kMoveLeft,
  kMoveLeftAndModifySelection,
  kMovePageDown,
  kMovePageDownAndModifySelection,
  kMovePageUp,
  kMovePageUpAndModifySelection,
  kMoveParagraphBackward,
  kMoveParagraphBackwardAndModifySelection,
  kMoveParagraphForward,
  kMoveParagraphForwardAndModifySelection,
  kMoveRight,
  kMoveRightAndModifySelection,
  kMoveToBeginningOfDocument,
  kMoveToBeginningOfDocumentAndModifySelection,
  kMoveToBeginningOfLine,
  kMoveToBeginningOfLineAndModifySelection,
  kMoveToBeginningOfParagraph,
  kMoveToBeginningOfParagraphAndModifySelection,
  kMoveToBeginningOfSentence,
  kMoveToBeginningOfSentenceAndModifySelection,
  kMoveToEndOfDocument,
  kMoveToEndOfDocumentAndModifySelection,
  kMoveToEndOfLine,
  kMoveToEndOfLineAndModifySelection,
  kMoveToEndOfParagraph,
  kMoveToEndOfParagraphAndModifySelection,
  kMoveToEndOfSentence,
  kMoveToEndOfSentenceAndModifySelection,
  kMoveToLeftEndOfLine,
  kMoveToLeftEndOfLineAndModifySelection,
  kMoveToRightEndOfLine,
  kMoveToRightEndOfLineAndModifySelection,
  kMoveUp,
  kMoveUpAndModifySelection,
  kMoveWordBackward,
  kMoveWordBackwardAndModifySelection,
  kMoveWordForward,
  kMoveWordForwardAndModifySelection,
  kMoveWordLeft,
  kMoveWordLeftAndModifySelection,
  kMoveWordRight,
  kMoveWordRightAndModifySelection,
  kOutdent,
  kOverWrite,
  kPaste,
  kPasteAndMatchStyle,
  kPasteGlobalSelection,
  kPrint,
  kRedo,
  kRemoveFormat,
  kScrollPageBackward,
  kScrollPageForward,
  kScrollLineUp,
  kScrollLineDown,
  kScrollToBeginningOfDocument,
  kScrollToEndOfDocument,
  kSelectAll,
  kSelectLine,
  kSelectParagraph,
  kSelectSentence,
  kSelectToMark,
  kSelectWord,
  kSetMark,
  kStrikethrough,
  kStyleWithCSS,
  kSubscript,
  kSuperscript,
  kSwapWithMark,
  kToggleBold,
  kToggleItalic,
  kToggleUnderline,
  kTranspose,
  kUnderline,
  kUndo,
  kUnlink,
  kUnscript,
  kUnselect,
  kUseCSS,
  kYank,
  kYankAndSelect,
  kAlignCenter,

  // This command is for internal use only; the current use case is pasting GIF
  // images selected from emoji picker on ChromeOS (the GIF URLs are from
  // tenor.com).
  kPasteFromImageURL,

  // Add new commands immediately above this line.
  kNumberOfCommandTypes,

  // These unsupported commands are listed here since they appear in the
  // Microsoft documentation used as the starting point for our DOM
  // executeCommand support.
  //
  // 2D-Position (not supported)
  // AbsolutePosition (not supported)
  // BlockDirLTR (not supported)
  // BlockDirRTL (not supported)
  // BrowseMode (not supported)
  // ClearAuthenticationCache (not supported)
  // CreateBookmark (not supported)
  // DirLTR (not supported)
  // DirRTL (not supported)
  // EditMode (not supported)
  // InlineDirLTR (not supported)
  // InlineDirRTL (not supported)
  // InsertButton (not supported)
  // InsertFieldSet (not supported)
  // InsertIFrame (not supported)
  // InsertInputButton (not supported)
  // InsertInputCheckbox (not supported)
  // InsertInputFileUpload (not supported)
  // InsertInputHidden (not supported)
  // InsertInputImage (not supported)
  // InsertInputPassword (not supported)
  // InsertInputRadio (not supported)
  // InsertInputReset (not supported)
  // InsertInputSubmit (not supported)
  // InsertInputText (not supported)
  // InsertMarquee (not supported)
  // InsertSelectDropDown (not supported)
  // InsertTextArea (not supported)
  // LiveResize (not supported)
  // MultipleSelection (not supported)
  // Open (not supported)
  // PlayImage (not supported)
  // Refresh (not supported)
  // RemoveParaFormat (not supported)
  // SaveAs (not supported)
  // SizeToControl (not supported)
  // SizeToControlHeight (not supported)
  // SizeToControlWidth (not supported)
  // Stop (not supported)
  // StopImage (not supported)
  // Unbookmark (not supported)
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_EDITING_COMMANDS_EDITING_COMMAND_TYPE_H_
