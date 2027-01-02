#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "a26_keyboard.h"
#include "browser_client.h"
#include "completion.h"
#include "config.h"
#include "sidebar_model.h"
#include "sidebar_pointer.h"
#include "include/base/cef_weak_ptr.h"
#include "include/cef_request_context.h"
#include "include/internal/vimbrowser_private_api.h"
#include "include/views/cef_box_layout.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_button_delegate.h"
#include "include/views/cef_fill_layout.h"
#include "include/views/cef_label_button.h"
#include "include/views/cef_overlay_controller.h"
#include "include/views/cef_panel.h"
#include "include/views/cef_textfield.h"
#include "include/views/cef_textfield_delegate.h"
#include "include/views/cef_window.h"
#include "ipc_server.h"
#include "tab.h"
#include "tab_strip.h"
#include "vim.h"

namespace vimbrowser {

using IpcReplyCallback = std::function<void(std::string)>;

class BrowserWindow final : public CefWindowDelegate,
                            public CefBrowserViewDelegate,
                            public CefButtonDelegate,
                            public CefTextfieldDelegate {
 public:
  explicit BrowserWindow(WindowSession session);

  void Create();
  // A timeout of 0 keeps the message until the next one.
  void SetStatusOutput(std::string message, int timeout_ms = 3000);
  void OnClientBrowserCreated(BrowserClient* client);
  void OnClientBeforeClose(BrowserClient* client);
  void OnClientLoadStart(BrowserClient* client, const std::string& url);
  void OnClientLoadEnd(BrowserClient* client);
  // The renderer of the main frame died.
  void OnClientPageCrashed(BrowserClient* client);
  // A new page or an error page took the place of the previous one.
  void OnClientPageReplaced(BrowserClient* client);
  void NotifyPageReady(uint64_t tab_id);
  void OnClientAddressChange(BrowserClient* client, const std::string& url);
  void OnClientAudioStateChanged(BrowserClient* client, bool audible);
  // A page took the mouse pointer, or gave it back.
  void OnClientPointerLockChanged(BrowserClient* client,
                                  CefRefPtr<CefBrowser> browser,
                                  bool locked);
  void OnClientTitleChange(BrowserClient* client, const std::string& title);
  void OnClientLoadingStateChange(BrowserClient* client,
                                  bool is_loading,
                                  bool can_go_back,
                                  bool can_go_forward);
  bool CanClientReceiveFocus(BrowserClient* client,
                             cef_focus_source_t source);
  void OnEditableFocusChanged(BrowserClient* client, CefRefPtr<CefFrame> frame,
                              std::string purpose);
  bool OnClientDoClose(BrowserClient* client);
  bool OnClientBeforePopup(BrowserClient* client,
                           CefRefPtr<BrowserClient> popup_client,
                           const std::string& target_url,
                           bool activate);
  void OnNamedRequestContextInitialized(
      std::string context_name,
      CefRefPtr<CefRequestContext> request_context);
  bool RunNativeContextMenu(
      BrowserClient* client,
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      CefRefPtr<CefContextMenuParams> params,
      CefRefPtr<CefRunContextMenuCallback> callback);
  bool OnNativeContextMenuCommand(BrowserClient* client,
                                  CefRefPtr<CefBrowser> browser,
                                  CefRefPtr<CefFrame> frame,
                                  CefRefPtr<CefContextMenuParams> params,
                                  int command_id,
                                  cef_event_flags_t event_flags);
  void OnNativeContextMenuDismissed(BrowserClient* client);
  bool OnClientMediaAccessRequest(
      BrowserClient* client,
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      const CefString& requesting_origin,
      uint32_t requested_permissions,
      CefRefPtr<CefMediaAccessCallback> callback);
  // Withdraws the client's requests, or only those whose document is gone when
  // |navigated| shows another one.
  void CancelMediaPermissionRequestsForClient(
      BrowserClient* client,
      CefRefPtr<CefFrame> navigated = nullptr);
  bool OnClientFileDialog(
      BrowserClient* client,
      CefRefPtr<CefBrowser> browser,
      cef_file_dialog_mode_t mode,
      const std::vector<CefString>& accept_filters,
      const std::vector<CefString>& accept_extensions,
      bool has_activation_nonce,
      uint64_t activation_nonce_high,
      uint64_t activation_nonce_low,
      CefRefPtr<CefFileDialogCallback> callback);
  bool GetRootWindowScreenRectForClient(BrowserClient* client,
                                        CefRect& rect) const;
  void OnNativeHintOpenTab(BrowserClient* client, const std::string& url);
  void OnNativeHintScrollTarget(BrowserClient* client,
                                int x,
                                int y,
                                bool is_page_scroller,
                                bool is_pdf_viewport);
  void OnNativeHintFocusedEditable(BrowserClient* client);
  void OnNativeHintsStopped(BrowserClient* client);
  void OnDevToolsNativeHintScrollTarget(int x,
                                        int y,
                                        bool is_page_scroller,
                                        bool is_pdf_viewport);
  void OnDevToolsNativeHintOpenTab(const std::string& url);
  void OnDevToolsNativeHintFocusedEditable();
  void OnDevToolsNativeHintsStopped();
  // Whether to end a key here that the page has left unhandled.
  bool KeepReturnedKey(const CefKeyEvent& event);
  bool HandleBrowserKeyEvent(const CefKeyEvent& event);
  void ShowDevToolsForClient(
      BrowserClient* client,
      const CefPoint& inspect_element_at = CefPoint());
  bool OnDevToolsDoClose(CefRefPtr<CefBrowser> browser);
  // Canonical vimbrowser IPC command dispatcher. Keep external app automation
  // here and documented in docs/ipc.md.
  void HandleIpcCommandAsync(const std::string& command, IpcReplyCallback reply);

  void OnWindowCreated(CefRefPtr<CefWindow> window) override;
#if defined(__APPLE__)
  // CEF keeps a normal resizable macOS window, but hides its title bar and
  // (via WithStandardWindowButtons' default) the traffic-light buttons.
  bool IsFrameless(CefRefPtr<CefWindow> window) override { return true; }
#endif
  void OnWindowDestroyed(CefRefPtr<CefWindow> window) override;
  void OnWindowActivationChanged(CefRefPtr<CefWindow> window,
                                 bool active) override;
  void OnWindowBoundsChanged(CefRefPtr<CefWindow> window,
                             const CefRect& new_bounds) override;
  void OnThemeColorsChanged(CefRefPtr<CefWindow> window,
                            bool chrome_theme) override;
  void OnBrowserCreated(CefRefPtr<CefBrowserView> browser_view,
                        CefRefPtr<CefBrowser> browser) override;
  void OnBrowserDestroyed(CefRefPtr<CefBrowserView> browser_view,
                          CefRefPtr<CefBrowser> browser) override;
  CefRefPtr<CefBrowserViewDelegate> GetDelegateForPopupBrowserView(
      CefRefPtr<CefBrowserView> browser_view,
      const CefBrowserSettings& settings,
      CefRefPtr<CefClient> client,
      bool is_devtools) override;
  bool OnPopupBrowserViewCreated(
      CefRefPtr<CefBrowserView> browser_view,
      CefRefPtr<CefBrowserView> popup_browser_view,
      bool is_devtools) override;
  bool CanClose(CefRefPtr<CefWindow> window) override;
  bool OnKeyEvent(CefRefPtr<CefWindow> window, const CefKeyEvent& event) override;
  bool OnAccelerator(CefRefPtr<CefWindow> window, int command_id) override;
  CefSize GetPreferredSize(CefRefPtr<CefView> view) override;
  CefSize GetMinimumSize(CefRefPtr<CefView> view) override;
  CefSize GetMaximumSize(CefRefPtr<CefView> view) override;
  void OnThemeChanged(CefRefPtr<CefView> view) override;
  void OnFocus(CefRefPtr<CefView> view) override;
  void OnBlur(CefRefPtr<CefView> view) override;
  cef_runtime_style_t GetWindowRuntimeStyle() override;
  cef_runtime_style_t GetBrowserRuntimeStyle() override;

  bool OnKeyEvent(CefRefPtr<CefTextfield> textfield,
                  const CefKeyEvent& event) override;
  bool OnTextfieldPressed(CefRefPtr<CefTextfield> textfield) override;
  bool OnTextfieldWheel(CefRefPtr<CefTextfield> textfield, int delta) override;
  void OnAfterUserAction(CefRefPtr<CefTextfield> textfield) override;
  void OnButtonPressed(CefRefPtr<CefButton> button) override;
  void OnButtonStateChanged(CefRefPtr<CefButton> button) override;

 private:
  enum class Mode {
    kNormal,
    kCommandOpenCurrent,
    kCommandOpenNext,
    kSidebarSearchForward,
    kSidebarSearchBackward,
  };

  enum class KeySource { kWindow, kBrowser };

  enum class FocusArea {
    kTabSidebar,
    kWebView,
    kDevTools,
    kCommandLine,
    kA26Url,
  };

  enum class CloseFocus {
    kPreviousTab,
    kNextTab,
  };

  struct CommandAutocompleteState {
    bool active = false;
    int selection = -1;
    std::string prefix;
    size_t token_start = 0;
    size_t completion_start = std::string::npos;
    std::vector<CompletionItem> matches;
    int name_columns = 0;
    int description_columns = 0;
    // Owner of the history rows; empty for :open history.
    std::string search_engine;
  };

  using SidebarItemType = sidebar::ItemType;
  using SidebarItemRef = sidebar::Item;
  using SidebarRowKind = sidebar::RowKind;
  using SidebarDisplayRow = sidebar::Row;
  using SidebarFolder = SavedSidebarFolder;

  enum class SidebarPromptPurpose {
    kNone,
    kCreateFolder,
    kMoveItems,
    kRenameFolder,
  };

  struct SidebarPromptContext {
    SidebarPromptPurpose purpose = SidebarPromptPurpose::kNone;
    uint64_t folder_id = 0;
    std::vector<SidebarItemRef> items;
  };

  struct SidebarRowViews {
    CefRefPtr<CefTextfield> row;
    SidebarItemRef item;
    sidebar::Painted painted;
    bool entry = true;
    bool styled = false;
  };

  struct SidebarLineViews {
    CefRefPtr<CefPanel> frame, line;
    std::optional<sidebar::LineRun> run;
  };

  struct ClosedTab {
    SavedTab tab;
    size_t index = 0;
    bool active = false;
  };

  // What one key press closed, and what one undo brings back.
  struct ClosedGroup {
    std::vector<SidebarFolder> folders;
    std::vector<ClosedTab> tabs;
  };

  struct MediaPermissionRequest {
    BrowserClient* client = nullptr;
    std::string origin;
    uint32_t requested_permissions = CEF_MEDIA_PERMISSION_NONE;
    CefRefPtr<CefMediaAccessCallback> callback;
    bool mock = false;
    CefRefPtr<CefFrame> frame;
  };

  enum class FileChooserUploadPhase {
    kNone,
    kArmed,
    kValidating,
    kConsumed,
    kFailed,
    kExpired,
    kCanceled,
  };

  struct FileChooserUpload {
    FileChooserUploadPhase phase = FileChooserUploadPhase::kNone;
    uint64_t generation = 0;
    uint64_t tab_id = 0;
    size_t file_count = 0;
    std::vector<std::string> paths;
    std::chrono::steady_clock::time_point expires_at;
    std::string error_code;
    std::string error_message;
    int error_file_index = -1;
    cef_file_dialog_mode_t dialog_mode = FILE_DIALOG_NUM_VALUES;
    bool automatic_activation = false;
    std::string activation_kind;
    std::string activation_selector;
    int activation_match_count = 0;
    uint64_t activation_nonce_high = 0;
    uint64_t activation_nonce_low = 0;
    CefRefPtr<CefFileDialogCallback> chooser_callback;
    IpcReplyCallback completion_reply;
  };

 public:
  struct ContextMenuItem {
    int command_id = 0;
    std::string label;
    std::string detail;
    char key = 0;
    bool enabled = true;
    bool separator = false;
  };

  struct NativeContextMenu {
    BrowserClient* client = nullptr;
    CefRefPtr<CefBrowser> browser;
    CefRefPtr<CefFrame> frame;
    CefRefPtr<CefRunContextMenuCallback> callback;
    int x = 0;
    int y = 0;
    int selected_index = -1;
    cef_context_menu_type_flags_t type_flags = CM_TYPEFLAG_NONE;
    cef_context_menu_media_type_t media_type = CM_MEDIATYPE_NONE;
    cef_context_menu_media_state_flags_t media_state_flags = CM_MEDIAFLAG_NONE;
    cef_context_menu_edit_state_flags_t edit_state_flags = CM_EDITFLAG_NONE;
    bool has_image_contents = false;
    bool editable = false;
    bool closing = false;
    std::string page_url;
    std::string frame_url;
    std::string link_url;
    std::string unfiltered_link_url;
    std::string source_url;
    std::string title_text;
    std::string selection_text;
    std::vector<ContextMenuItem> items;
    // The sidebar row the menu belongs to, instead of a place on a page.
    sidebar::Item sidebar_item;
    bool delete_confirmation = false;
  };

 private:
  void BuildChrome();
  void BuildA26Chrome();
  void RegisterDwmSaveArgv();
  void AddTab(std::string url,
              bool activate,
              std::string context_name = {},
              bool from_page = false);
  void AddTabAfterSelection(std::string url, bool activate,
                            bool from_page = false);
  std::optional<size_t> NewTabInsertionAnchorIndex() const;
  void InsertTab(SavedTab saved, size_t index, bool activate,
                 bool defer_load = false, bool from_page = false);
  Tab MakeTab(SavedTab saved) const;
  bool AddContextTab(std::string context_name,
                     std::string url,
                     bool activate,
                     std::string* error);
  CefRefPtr<CefRequestContext> RequestContextForName(
      const std::string& context_name,
      std::string* error = nullptr);
  bool EnsureTabBrowser(size_t index);
  std::optional<size_t> IndexOfClient(const BrowserClient* client) const;
  bool SetTabActivity(uint64_t tab_id, int duration_ms = 60000,
                      bool extend_only = true);
  void ApplyTabActivity(uint64_t tab_id);
  using ActivityTime = std::chrono::steady_clock::time_point;
  void ScheduleActivityExpiry();
  void ExpireTabActivity(ActivityTime wakeup);
  void AdoptPopup(BrowserClient* client);
  void InsertPopupTab(CefRefPtr<CefBrowserView> popup_browser_view,
                      CefRefPtr<BrowserClient> popup_client,
                      std::string url,
                      size_t index,
                      bool activate,
                      uint64_t folder_id,
                      uint64_t sidebar_sort_order,
                      std::string context_name);
  void ActivateTab(size_t index);
  void UpdateClientUrl(BrowserClient* client,
                       const std::string& url,
                       bool force_update);
  void ScheduleActiveBrowserSync();
  void ApplyActiveBrowserSelection();
  void ReloadTab(Tab* tab, bool ignore_cache);
  // Gives the keyboard to the page, or to the notice in place of a crashed one.
  void FocusPage(Tab& tab);
  void FocusPageIfShown(Tab& tab);
  void UpdateCrashNotice();
  void ScheduleStateSave();
  void FlushScheduledState();
  void ActivateRelative(int delta);
  void ActivateFirstTab();
  void ActivateLastTab();
  void ScheduleActivePageBlur();
  void BlurPageFocus(CefRefPtr<CefBrowser> browser);
  void ForwardKeyToActivePage(const CefKeyEvent& event);
  void ClearForwardingKeyGuard();
  void ClearForwardingDevToolsKeyGuard();
  void MoveActiveTab(int delta);
  bool MoveTabToIndex(size_t from, size_t to);
  CefRefPtr<CefBrowser> BrowserForTabId(uint64_t tab_id,
                                        std::string* error,
                                        size_t* index_out = nullptr) const;
  void CloneActiveTab();
  void CloseActiveTab(CloseFocus focus_after_close = CloseFocus::kPreviousTab);
  void CloseTabAtIndex(size_t closing,
                       CloseFocus focus_after_close = CloseFocus::kPreviousTab);
  void CloseTabBackend(Tab& tab);
  void CloseTabsInDeletedSidebarFolders(
      const std::unordered_set<uint64_t>& folder_ids);
  void QuitBrowser();
  void UndoCloseTab();
  void AppendIpcHeader(std::string& out, bool include_tab_count) const;
  std::string TabsJson() const;
  void AppendTabJson(std::string& out, const Tab& tab, size_t index) const;
  // The socket transport serializes commands. Retain just one parsed command
  // until its requested tab completes initial navigation.
  struct PendingPageCommand {
    uint64_t tab_id;
    uint64_t sequence;
    std::chrono::steady_clock::time_point deadline;
    bool wait_for_load;
    std::vector<std::string> argv;
    IpcReplyCallback reply;
  };
  void ResumePageCommand(uint64_t sequence, bool timeout);
  void CancelPageCommand(uint64_t tab_id);
  void DispatchIpcCommand(const std::vector<std::string>& argv,
                          IpcReplyCallback reply);
  std::string HandleSyncIpcCommand(const std::vector<std::string>& argv);
  std::string FrameTreeJson(uint64_t tab_id) const;
  void HandleInputIpcCommand(const std::string& command,
                             uint64_t tab_id,
                             const std::string& encoded,
                             IpcReplyCallback reply);
  void HandleInspectControlsIpcCommand(uint64_t tab_id,
                                       std::string encoded_query,
                                       IpcReplyCallback reply);
  void RunDocumentCommand(uint64_t tab_id,
                          const std::string& frame_id,
                          vimbrowser_document_command_t command,
                          const std::string& source,
                          IpcReplyCallback reply,
                          int timeout_ms = 10000);
  void ReadJsFileForIpc(uint64_t tab_id,
                        std::string path,
                        IpcReplyCallback reply);
  void FinishJsFileForIpc(uint64_t tab_id,
                          std::string code,
                          std::string error,
                          IpcReplyCallback reply);
  void HandleCookiesIpcCommand(uint64_t tab_id,
                               std::string url_override,
                               IpcReplyCallback reply);
  void HandleCookiesForUrlIpcCommand(std::string url, IpcReplyCallback reply);
  void HandleCookieDeleteIpcCommand(uint64_t tab_id,
                                    std::string name,
                                    IpcReplyCallback reply);
  void HandleCookieSetIpcCommand(uint64_t tab_id,
                                 std::string name,
                                 std::string value,
                                 std::string domain,
                                 std::string path,
                                 IpcReplyCallback reply);
  void HandleNetworkReplayIpcCommand(uint64_t tab_id,
                                     uint64_t request_id,
                                     IpcReplyCallback reply);
  void HandleNetworkExecuteIpcCommand(uint64_t tab_id,
                                      std::string encoded_payload,
                                      IpcReplyCallback reply);
  void ExpireNetworkWait(uint64_t tab_id, uint64_t ticket);
  void HandleScreenshotIpcCommand(uint64_t tab_id, IpcReplyCallback reply);
  std::string ArmFileChooserUpload(uint64_t tab_id,
                                   std::vector<std::string> paths);
  void StartFileChooserActivationUpload(uint64_t tab_id,
                                        std::string selector,
                                        std::vector<std::string> paths,
                                        IpcReplyCallback reply);
  void StartFileChooserHandleUpload(uint64_t tab_id,
                                    std::string handle,
                                    std::vector<std::string> paths,
                                    IpcReplyCallback reply);
  std::string FileChooserUploadStatusJson(uint64_t tab_id) const;
  std::string CancelFileChooserUpload(uint64_t tab_id);
  void ExpireFileChooserUpload(uint64_t generation);
  void FinishFileChooserElementActivation(uint64_t generation,
                                          int result,
                                          int match_count);
  void ReplyToAutomaticFileChooserUpload(bool success);
  void CancelFileChooserUploadForClient(BrowserClient* client,
                                        std::string code,
                                        std::string message);
  void FinishFileChooserUploadValidation(
      uint64_t generation,
      bool valid,
      std::string error_code,
      std::string error_message,
      int error_file_index,
      std::vector<std::string> canonical_paths,
      CefRefPtr<CefFileDialogCallback> callback);
  std::string ActiveTabUrl() const;
  std::string ActiveTabTitle() const;
  CefRefPtr<CefBrowser> ActiveBrowser() const;
  void BeginCommand(Mode mode);
  void BeginCommandText(std::string text);
  void CommitCommand();
  void CancelCommand();
  bool HandleCommandModeKey(const CefKeyEvent& event);
  void ClearCommandAutocomplete();
  void UpdateCommandAutocomplete();
  void AppendTabFocusMatches(const std::string& prefix,
                             std::vector<CompletionItem>& matches) const;
  void AppendFolderDestinationMatches(
      const std::string& prefix,
      const std::vector<SidebarItemRef>& moving_items,
      std::vector<CompletionItem>& matches) const;
  bool CycleCommandAutocomplete(int direction);
  bool DeleteSelectedCommandAutocomplete();
  bool HandleCommandXDeleteCompletion(const CefKeyEvent& event);
  void FillCommandAutocomplete(const CompletionItem& item);
  int CommandAutocompleteVisibleRows() const;
  int CommandAutocompleteHeight() const;
  int CommandAutocompleteWidth() const;
  void SetCommandText(std::string text);
  bool SyncCommandTextFromField();
  void UpdateAutocompleteView();
  void Layout();
  bool RefreshSidebar();
  void ScheduleSidebarRefresh();
  void RefreshSidebarRow(size_t index);
  bool MatchesSidebarSearch(const sidebar::Entry& entry,
                            const std::string& query) const;
  std::vector<SidebarDisplayRow> BuildSidebarDisplayRows() const;
  static cef_color_t SidebarColor(sidebar::Color color);
  void StyleSidebarRow(SidebarRowViews& views);
  void ColorSidebarRowText(SidebarRowViews& views);
  void PlaceSidebarLines();
  void SetSidebarTree(bool tree);
  void StepSidebarMarks(int delta);
  uint64_t SidebarItemFolder(const SidebarItemRef& item) const;
  // The folder that takes a new tab.
  uint64_t SidebarDestinationFolder() const;
  bool IsSidebarFolderOpen(uint64_t folder_id) const;
  void RevealSidebarFolder(uint64_t folder_id);
  void SetSidebarFolderExpanded(uint64_t folder_id, bool expanded);
  void OpenSelectedSidebarItem();
  void CloseSelectedSidebarFolder();
  void MoveSidebarSelectionToAudible(int direction);
  void MoveSidebarSelectionToFolder(int direction);
  void ToggleSelectedTabStar();
  void OpenSidebarMenu();
  void SelectSidebarMenuRow(int index);
  void RunSidebarMenuCommand(SidebarItemRef item, int command_id);
  void OnSidebarPointer(bool right_press, double x, double y);
  void UpdateSidebarPointer();
  void EnsureSidebarSelection();
  void RevealTabInSidebar(size_t index);
  void MoveSidebarSelection(int delta);
  void MoveSidebarSelectionByKey(int direction);
  void MoveSidebarSelectionToEdge(bool last);
  bool ScrollSidebarByKey(char key);
  size_t SidebarFixedRowCount(
      const std::vector<SidebarDisplayRow>& rows) const;
  size_t SidebarViewportRowCapacity(size_t fixed_rows) const;
  size_t SnapSidebarScrollOffset(
      const std::vector<SidebarDisplayRow>& rows,
      size_t fixed_rows,
      size_t viewport_rows,
      size_t offset,
      int direction) const;
  void EnsureSidebarSelectionVisible(
      const std::vector<SidebarDisplayRow>& rows);
  void ActivateSidebarItem(const SidebarItemRef& item);
  void EnterSidebarFolder(uint64_t folder_id);
  void LeaveSidebarFolder();
  void ToggleSidebarVisualSelection();
  void ToggleSelectedSidebarItemPinned();
  bool SetSidebarItemPinned(const SidebarItemRef& item, bool pinned);
  bool SetTabPinned(uint64_t tab_id, bool pinned);
  bool SetFolderPinned(uint64_t folder_id, bool pinned);
  std::vector<SidebarItemRef> SelectedSidebarItems() const;
  SidebarItemRef SidebarFocusTargetAfterRemovingItems(
      const std::vector<SidebarItemRef>& items) const;
  void BeginCreateFolderPrompt();
  void BeginMoveSidebarItemsPrompt();
  void BeginRenameFolderPrompt();
  bool CommitSidebarFolderCommand(const std::string& command,
                                  const std::string& args);
  uint64_t CreateSidebarFolder(std::string name,
                               uint64_t parent_id,
                               const std::vector<SidebarItemRef>& items = {});
  bool RenameSidebarFolder(uint64_t folder_id, std::string name);
  bool MoveSidebarItems(const std::vector<SidebarItemRef>& items,
                        uint64_t destination_folder_id);
  bool MoveSelectedSidebarItem(int delta, bool to_end = false);
  bool MoveSidebarItemsOut(const std::vector<SidebarItemRef>& items,
                           bool to_top_level = false);
  bool DeleteSidebarFolder(uint64_t folder_id, bool unwrap);
  void DeleteSelectedSidebarItems();
  void CloseSidebarItems(const std::vector<SidebarItemRef>& items);
  void RedoCloseTab();
  void ClearSidebarDeleteConfirmation(uint64_t generation);
  void UnwrapSelectedSidebarFolder();
  const SidebarFolder* FindSidebarFolder(uint64_t folder_id) const;
  SidebarFolder* FindSidebarFolder(uint64_t folder_id);
  bool SidebarFolderExists(uint64_t folder_id) const;
  bool SidebarFolderIsDescendantOf(uint64_t folder_id,
                                   uint64_t ancestor_id) const;
  std::string SidebarFolderPath(uint64_t folder_id) const;
  std::optional<uint64_t> ResolveSidebarFolderDestination(
      const std::string& text,
      const std::vector<SidebarItemRef>& moving_items) const;
  uint64_t NextSidebarSortOrder(uint64_t parent_id) const;
  uint64_t SidebarSortOrderAfterItem(const SidebarItemRef& item);
  uint64_t SidebarSortOrderAtTop(uint64_t folder_id);
  void SetSidebarItemOrder(const sidebar::Entry& entry, uint64_t order);
  uint64_t NewTabFolderId() const;
  bool IsSidebarSearchMode() const;
  std::string ActiveSidebarSearchQuery() const;
  void BeginSidebarSearch(bool forward);
  void UpdateSidebarSearchLive();
  void CommitSidebarSearch();
  bool JumpSidebarSearch(bool forward);
  std::optional<SidebarItemRef> FindSidebarSearchMatch(
      const std::string& query,
      const SidebarItemRef& from,
      bool forward) const;
  void ClearSidebarSearchHighlights();
  void RestoreSidebarSearchOrigin();
  std::string SidebarJson() const;
  std::string FoldersJson() const;
  void SetFocusArea(FocusArea area);
  void FocusRelative(int delta);
  void ToggleSidebar();
  void ToggleDevTools();
  void CloseDevTools();
  void ClearDevToolsViewState();
  void RetireDevToolsBrowserView();
  void ReleaseDevToolsBrowserView(CefRefPtr<CefBrowserView> browser_view);
  bool DevToolsBrowsersOpen() const;
  void MaybeFinishWindowClose();
  bool FocusAreaAvailable(FocusArea area) const;
  bool DispatchKeyEvent(const CefKeyEvent& event, KeySource source);
  bool HandleGlobalFocusKey(const CefKeyEvent& event);
  void MaybeArmModifiedSpaceKeyUpSuppression(const CefKeyEvent& event);
  bool HandleModifiedSpaceKeyUpSuppression(const CefKeyEvent& event);
  void ClearModifiedSpaceKeyUpSuppression(uint64_t generation);
  bool HandleWebsiteModeKey(const CefKeyEvent& event);
  bool HandleWebsiteCommandKey(const CefKeyEvent& event);
  bool HandleDevToolsModeKey(const CefKeyEvent& event);
  std::optional<bool> HandlePageShortcut(const CefKeyEvent& event,
                                         bool allow_forward_to_page);
  void ResetWebsitePendingKeys();
  // Takes the mouse pointer back from the active page.
  void ReleasePointer();
  bool StopPageNativeHintsForClient(BrowserClient* client);
  bool StartNativeHints(const CefKeyEvent& event);
  bool StartDevToolsNativeHints(const CefKeyEvent& event);
  void ScrollActivePageBy(int dy);
  void ScrollDevToolsBy(int dy);
  void CycleDevToolsPanel(int delta);
  void ScrollActivePageToTop();
  void ScrollActivePageToBottom();
  void StartPageSearch(std::string text, bool forward);
  void FindNextPageSearch(bool reverse_direction);
  void ClearPageSearchHighlights();
  void OpenClipboard(bool new_tab);
  void RecordOpenHistory(const std::string& text);
  void RecordSearchHistory(const std::string& engine,
                           const std::string& query);
  void ZoomActivePage(cef_zoom_command_t command);
  void YankActiveUrl();
  void YankActiveTitle();
  void YankActiveMarkdown();
  void YankActiveDom();
  void StartMuseScorePdfDownload();
  void OnMuseScoreMetadata(std::string response);
  void RunMuseScorePdfDownload(std::string title,
                               std::vector<std::string> urls,
                               std::string download_directory);
  void UpdateMuseScorePdfStatus(std::string message);
  void FinishMuseScorePdfDownload(std::string output_path,
                                  std::string error);
  void RestyleView(CefRefPtr<CefView> view);
  void ClearStatusOutputForGeneration(uint64_t generation);
  void UpdateStatusBar();
  void UpdateA26Chrome();
  void SelectA26UrlAfterFocus();
  void CommitA26Url();
  void CancelA26Url();
  void FinishA26ChromeAction();
  void RequestA26Keyboard(A26KeyboardPurpose purpose);
  void SyncA26KeyboardForActivePage();
  void RestoreA26PageFocus(uint64_t generation, uint64_t tab_id);
  void UpdateCommandView();
  void StartA26TouchWatcher();
  void StopA26TouchWatcher();
  void RunA26TouchWatcher();
  void UpdateA26MouseBounds();
  void HandleA26MouseControl(size_t control_index);
  void HandleA26TouchScroll(int x, int y, int dx, int dy);
  void HandleA26PinchZoom(bool zoom_in);
  void FocusA26UrlFromTouch();
  void ClearA26ControlDedup(int control_id, uint64_t generation);
  void HandleSidebarMouseWheel(int direction);
  void UpdateModeIndicator();
  void SetShowModeIndicator(bool visible);
  void UpdateFpsIndicator();
  void SetShowFpsIndicator(bool visible);
  void SetShowStatusLine(bool visible);
  void SetShaderEnabled(bool enabled);
  void ScheduleFpsIndicatorUpdate();
  void OnFpsIndicatorUpdateTimer();
  std::string IpcStatusJson() const;
  void SaveState();
  void RebuildCommandCells();
  void RebuildAutocompleteRows();
  std::string ModeIndicatorText() const;
  cef_color_t ModeIndicatorColor() const;
  cef_color_t SidebarBorderColor() const;
  cef_color_t StatusBarBackgroundColor() const;
  bool HandleNormalModeKey(const CefKeyEvent& event);
  bool AllTabBrowsersClosed() const;
  Tab* ActiveTab();
  bool PageHasFocusedEditable(const CefKeyEvent& event);
  std::optional<uint32_t> RememberedMediaPermission(
      const MediaPermissionRequest& request) const;
  bool CanShowMediaPermission(const MediaPermissionRequest& request) const;
  void ShowNextMediaPermissionRequest();
  void CheckMediaPermissionFrame();
  void ShowMockMediaPermissionPrompt();
  void UpdateMediaPermissionPrompt();
  void ResolveActiveMediaPermissionRequest(bool allow, bool remember);
  void DismissActiveMediaPermissionRequest();
  void CancelAllMediaPermissionRequests();
  bool MediaPermissionInputAfterPause();
  bool HandleMediaPermissionPromptKey(const CefKeyEvent& event);
  void EnsureContextMenuViews();
  void BuildNativeContextMenuItems(NativeContextMenu* menu);
  void RebuildNativeContextMenuRows();
  void LayoutNativeContextMenu(int window_width, int window_height);
  bool HandleNativeContextMenuKey(const CefKeyEvent& event);
  void SelectNativeContextMenuRelative(int delta);
  void UpdateNativeContextMenuSelection();
  void ActivateNativeContextMenuRow(size_t row_index);
  void HoverNativeContextMenuRow(size_t row_index);
  void CompleteNativeContextMenu(int command_id);
  void CancelNativeContextMenu();
  void HideNativeContextMenuViews();
  int NativeContextMenuWidth() const;
  int NativeContextMenuHeight() const;
  void CopyContextImageToClipboard(CefRefPtr<CefBrowser> browser,
                                   const std::string& image_url);

  std::vector<SavedTab> initial_tabs_;
  std::string state_path_;
  std::string dwm_save_argv_;
  std::string root_cache_path_;
  size_t initial_active_index_ = 0;
  std::string command_text_;
  std::string status_output_text_;
  std::string page_search_text_;
  std::string sidebar_search_query_;
  SidebarItemRef sidebar_search_saved_item_;
  uint64_t sidebar_search_saved_folder_id_ = 0;
  size_t sidebar_search_saved_scroll_offset_ = 0;
  SessionData persisted_;
  struct NamedContext {
    CefRefPtr<CefRequestContext> context;
    bool ready = false;
    std::unordered_set<uint64_t> waiting;
  };
  std::unordered_map<std::string, NamedContext> request_contexts_;
  std::string website_pending_keys_;
  std::string sidebar_pending_keys_;
  ClosedGroup& ClosingGroup();
  std::vector<ClosedGroup> closed_groups_;
  // Items that an undo brought back, newest last.
  std::vector<std::vector<SidebarItemRef>> reopened_groups_;
  // Closes join the newest group while several belong together.
  bool closing_together_ = false;
  vim::LineEditState command_vim_;
  CommandAutocompleteState command_autocomplete_;
  std::vector<MediaPermissionRequest> queued_media_permissions_;
  std::optional<MediaPermissionRequest> active_media_permission_;
  // When the prompt appeared, last saw a key or click, or came back with its
  // window.
  std::chrono::steady_clock::time_point media_permission_input_at_;
  bool media_permission_check_pending_ = false;
  Mode mode_ = Mode::kNormal;
  FocusArea focus_area_ = FocusArea::kWebView;
  FocusArea previous_focus_area_ = FocusArea::kWebView;
  vim::Mode website_mode_ = vim::Mode::kWebsiteNormal;
  // Set while a page has the mouse pointer, which puts it in insert mode.
  std::optional<vim::Mode> mode_before_pointer_lock_;
  vim::Mode devtools_mode_ = vim::Mode::kNormal;
  std::optional<char> suppress_next_website_char_;
  std::optional<char> suppress_next_devtools_char_;
  bool suppress_next_char_event_ = false;
  // The key that opened the command line may still put its character there.
  bool command_opening_char_pending_ = false;
  bool sidebar_visible_ = true;
  bool sidebar_tree_ = true;
  sidebar::Marks sidebar_marks_ = sidebar::Marks::kRight;
  SidebarPointer sidebar_pointer_;
  bool bulk_tab_update_ = false;
  bool show_mode_indicator_ = true;
  bool show_fps_indicator_ = false;
  bool show_statusline_ = true;
  bool shader_enabled_ = true;
  bool a26_shell_ = false;
  bool a26_xtest_char_workaround_ = false;
  bool a26_url_focused_ = false;
  bool a26_url_editing_ = false;
  bool dwm_save_registered_ = false;
  bool forwarding_key_to_page_ = false;
  bool forwarding_key_to_devtools_ = false;
  bool suppress_modified_space_key_up_ = false;
  bool modified_space_key_up_clear_scheduled_ = false;
  uint64_t modified_space_key_up_generation_ = 0;
  bool fps_update_scheduled_ = false;
  bool native_hints_active_ = false;
  bool sending_hint_key_ = false;
  bool page_search_forward_ = true;
  bool page_search_highlights_visible_ = false;
  bool sidebar_search_highlights_visible_ = false;
  bool sidebar_search_committing_ = false;
  bool sidebar_search_forward_ = true;
  bool devtools_has_scroll_target_ = false;
  int devtools_scroll_target_x_ = 1;
  int devtools_scroll_target_y_ = 1;
  bool devtools_scroll_target_is_page_ = true;
  bool last_tab_close_placeholder_ = false;
  bool musescore_download_in_progress_ = false;
  bool window_close_pending_ = false;
  bool window_close_allowed_ = false;
  uint64_t rejected_background_focus_requests_ = 0;
  std::set<std::pair<ActivityTime, uint64_t>> activity_expirations_;
  std::optional<ActivityTime> activity_wakeup_;
  bool selection_sync_pending_ = false;
  bool state_save_pending_ = false;
  bool state_dirty_ = false;
  bool sidebar_refresh_pending_ = false;
  uint64_t status_output_generation_ = 0;
  uint64_t sidebar_delete_generation_ = 0;
  uint64_t a26_control_dedup_generation_ = 0;
  uint64_t a26_page_focus_generation_ = 0;
  int a26_last_control_id_ = 0;
  uint64_t next_folder_id_ = 1;
  int page_search_browser_id_ = 0;
  std::atomic<bool> a26_touch_running_{false};
  std::atomic<bool> a26_menu_visible_{false};
#if defined(__linux__)
  int a26_touch_shutdown_[2] = {-1, -1};
#endif
  std::atomic<int> a26_layout_width_{0};
  std::atomic<int> a26_layout_height_{0};
  std::atomic<unsigned long> a26_mouse_window_{0};
  int laid_out_content_width_ = 0;
  int laid_out_content_height_ = 0;
  TabStrip<Tab> tabs_;
  uint64_t current_sidebar_folder_id_ = 0;
  SidebarItemRef sidebar_selected_item_;
  SidebarItemRef sidebar_visual_anchor_;
  size_t sidebar_scroll_offset_ = 0;
  SidebarPromptContext sidebar_prompt_;
  std::optional<PendingPageCommand> pending_page_;
  uint64_t page_sequence_ = 0;
  FileChooserUpload file_chooser_upload_;

  CefRefPtr<CefWindow> window_;
  CefRefPtr<CefPanel> root_panel_;
  CefRefPtr<CefPanel> main_panel_;
  CefRefPtr<CefPanel> sidebar_panel_;
  // Behind the rows, which are transparent.
  CefRefPtr<CefPanel> sidebar_lines_panel_;
  std::vector<SidebarLineViews> sidebar_line_views_;
  std::vector<sidebar::LineRun> sidebar_lines_;
  CefRefPtr<CefPanel> sidebar_content_panel_;
  CefRefPtr<CefPanel> sidebar_border_panel_;
  CefRefPtr<CefPanel> sidebar_border_overlay_panel_;
  std::vector<SidebarRowViews> sidebar_rows_;
  CefRefPtr<CefTextfield> sidebar_spacer_;
  CefRefPtr<CefPanel> content_panel_;
  CefRefPtr<CefPanel> content_inner_panel_;
  CefRefPtr<CefPanel> crash_notice_panel_;
  CefRefPtr<CefTextfield> crash_notice_keys_;
  CefRefPtr<CefLabelButton> crash_notice_label_;
  CefRefPtr<CefOverlayController> crash_notice_overlay_;
  bool crash_notice_visible_ = false;
  CefRefPtr<CefPanel> devtools_panel_;
  CefRefPtr<CefPanel> devtools_content_panel_;
  CefRefPtr<CefBrowserView> devtools_browser_view_;
  CefRefPtr<CefBrowserViewDelegate> devtools_browser_view_delegate_;
  // DevTools BrowserViews whose browser has not been destroyed yet (the
  // current one plus any replaced or closing ones).
  std::vector<CefRefPtr<CefBrowserView>> devtools_browser_views_;
  CefRefPtr<CefClient> devtools_client_;
  CefRefPtr<CefPanel> status_bar_panel_;
  CefRefPtr<CefPanel> status_sidebar_spacer_panel_;
  CefRefPtr<CefPanel> status_border_panel_;
  CefRefPtr<CefPanel> status_content_panel_;
  CefRefPtr<CefTextfield> status_output_field_;
  CefRefPtr<CefTextfield> status_mode_field_;
  CefRefPtr<CefLabelButton> status_url_label_;
  CefRefPtr<CefPanel> a26_chrome_panel_;
  CefRefPtr<CefPanel> a26_navigation_panel_;
  CefRefPtr<CefPanel> a26_bottom_reserve_panel_;
  CefRefPtr<CefLabelButton> a26_back_button_;
  CefRefPtr<CefLabelButton> a26_forward_button_;
  CefRefPtr<CefTextfield> a26_url_field_;
  CefRefPtr<CefLabelButton> a26_reload_button_;
  CefRefPtr<CefLabelButton> a26_tabs_button_;
  CefRefPtr<CefOverlayController> a26_navigation_overlay_;
  CefRefPtr<CefPanel> command_panel_;
  CefRefPtr<CefPanel> command_content_panel_;
  CefRefPtr<CefPanel> command_separator_panel_;
  CefRefPtr<CefTextfield> command_field_;
  CefRefPtr<CefOverlayController> command_overlay_;
  CefRefPtr<CefOverlayController> command_separator_overlay_;
  CefRefPtr<CefPanel> autocomplete_panel_;
  std::vector<CefRefPtr<CefTextfield>> autocomplete_rows_;
  CefRefPtr<CefOverlayController> autocomplete_overlay_;
  CefRefPtr<CefPanel> mode_indicator_panel_;
  CefRefPtr<CefLabelButton> mode_indicator_label_;
  CefRefPtr<CefOverlayController> mode_indicator_overlay_;
  CefRefPtr<CefPanel> fps_indicator_panel_;
  CefRefPtr<CefLabelButton> fps_indicator_label_;
  CefRefPtr<CefOverlayController> fps_indicator_overlay_;
  CefRefPtr<CefOverlayController> sidebar_border_overlay_;
  CefRefPtr<CefPanel> media_permission_panel_;
  CefRefPtr<CefPanel> media_permission_top_border_panel_;
  CefRefPtr<CefPanel> media_permission_bottom_border_panel_;
  CefRefPtr<CefPanel> media_permission_left_border_panel_;
  CefRefPtr<CefPanel> media_permission_right_border_panel_;
  CefRefPtr<CefPanel> media_permission_content_panel_;
  CefRefPtr<CefTextfield> media_permission_title_field_;
  CefRefPtr<CefTextfield> media_permission_origin_field_;
  CefRefPtr<CefTextfield> media_permission_body_field_;
  CefRefPtr<CefTextfield> media_permission_hint_field_;
  CefRefPtr<CefPanel> media_permission_button_panel_;
  CefRefPtr<CefLabelButton> media_permission_allow_button_;
  CefRefPtr<CefLabelButton> media_permission_deny_button_;
  CefRefPtr<CefOverlayController> media_permission_overlay_;
  CefRefPtr<CefOverlayController> media_permission_top_border_overlay_;
  CefRefPtr<CefOverlayController> media_permission_bottom_border_overlay_;
  CefRefPtr<CefOverlayController> media_permission_left_border_overlay_;
  CefRefPtr<CefOverlayController> media_permission_right_border_overlay_;
  std::optional<NativeContextMenu> native_context_menu_;
  CefRefPtr<CefLabelButton> context_menu_backdrop_button_;
  CefRefPtr<CefOverlayController> context_menu_backdrop_overlay_;
  CefRefPtr<CefPanel> context_menu_panel_;
  std::vector<CefRefPtr<CefLabelButton>> context_menu_rows_;
  CefRefPtr<CefOverlayController> context_menu_overlay_;
  std::thread a26_touch_thread_;
  std::unique_ptr<A26KeyboardClient> a26_keyboard_;
  std::unique_ptr<IpcServer> ipc_server_;
  uint64_t network_wait_ticket_ = 0;
  uint64_t devtools_opener_tab_id_ = 0;
  bool devtools_visible_ = false;

  base::WeakPtrFactory<BrowserWindow> weak_factory_{this};

  IMPLEMENT_REFCOUNTING(BrowserWindow);
  DISALLOW_COPY_AND_ASSIGN(BrowserWindow);
};

}  // namespace vimbrowser
