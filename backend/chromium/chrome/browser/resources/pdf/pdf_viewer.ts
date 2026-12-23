// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// clang-format off
import './elements/viewer_error_dialog.js';
import './elements/viewer_password_dialog.js';
import './elements/viewer_pdf_sidenav.js';
import './elements/viewer_properties_dialog.js';
import './elements/viewer_toolbar.js';

import {assert, assertNotReached} from 'chrome://resources/js/assert.js';
import type {LoadTimeDataRaw} from 'chrome://resources/js/load_time_data.js';
import {listenOnce} from 'chrome://resources/js/util.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {Bookmark} from './bookmark_type.js';
import type {BrowserApi} from './browser_api.js';
import {SaveRequestType} from './browser_api.js';
import type {Attachment, DocumentMetadata, Point} from './constants.js';
import {FittingType, FormFieldFocusType} from './constants.js';
import type {MessageData, VimbrowserHintLink} from './controller.js';
import {PluginController} from './controller.js';
import type {ChangePageAndXyDetail, ChangePageDetail, NavigateDetail} from './elements/viewer_bookmark.js';
import type {ViewerErrorDialogElement} from './elements/viewer_error_dialog.js';
import type {ViewerPasswordDialogElement} from './elements/viewer_password_dialog.js';
import type {ViewerToolbarElement} from './elements/viewer_toolbar.js';
import {LocalStorageProxyImpl} from './local_storage_proxy.js';
import {convertDocumentDimensionsMessage, convertFormFocusChangeMessage, convertLoadProgressMessage, convertSendKeyEventMessage} from './message_converter.js';
import {NavigatorDelegateImpl, PdfNavigatorImpl, WindowOpenDisposition} from './navigator.js';
import type {PdfNavigator} from './navigator.js';
import {LoadState} from './pdf_scripting_api.js';
import {getCss} from './pdf_viewer.css.js';
import {getHtml} from './pdf_viewer.html.js';
import {PdfViewerBaseElement} from './pdf_viewer_base.js';
import type {DocumentDimensionsMessageData} from './pdf_viewer_utils.js';
import {hasCtrlModifier, hasCtrlModifierOnly, shouldIgnoreKeyEvents, verifyPdfHeader} from './pdf_viewer_utils.js';
// clang-format on

interface EmailMessageData {
  type: string;
  to: string;
  cc: string;
  bcc: string;
  subject: string;
  body: string;
}

interface NavigateMessageData {
  type: string;
  url: string;
  disposition: WindowOpenDisposition;
}

interface ZoomBounds {
  min: number;
  max: number;
}

interface VimbrowserPdfWindow extends Window {
  __vimbrowserPdfScrollBy?: (dy: number, instant?: boolean) => boolean;
}

const VIMBROWSER_PDF_SMOOTH_SCROLL_FACTOR: number = 0.3;

/**
 * Return the filename component of a URL, percent decoded if possible.
 * Exported for tests.
 */
export function getFilenameFromURL(url: string): string {
  // Ignore the query and fragment.
  const mainUrl = url.split(/#|\?/)[0] || '';
  const components = mainUrl.split(/\/|\\/);
  const filename = components[components.length - 1] || '';
  try {
    return decodeURIComponent(filename);
  } catch (e) {
    if (e instanceof URIError) {
      return filename;
    }
    throw e;
  }
}

function eventToPromise(event: string, target: HTMLElement): Promise<void> {
  return new Promise(
      resolve => listenOnce(target, event, (_e: Event) => resolve()));
}

// Unlike hasCtrlModifierOnly(), this always checks `e.ctrlKey` and not
// `e.metaKey`. Whereas hasCtrlModifierOnly() will flip the two modifiers on
// macOS.
function hasFixedCtrlModifierOnly(e: KeyboardEvent): boolean {
  return e.ctrlKey && !e.shiftKey && !e.altKey && !e.metaKey;
}

const LOCAL_STORAGE_SIDENAV_COLLAPSED_KEY: string = 'sidenavCollapsed';

/**
 * The background color used for the regular viewer.
 */
// LINT.IfChange(PdfBackgroundColor)
const BACKGROUND_COLOR: number = 0xff282828;
// clang-format off
// LINT.ThenChange(//components/pdf/resources/pdf_embedder.html:PdfBackgroundColor, //components/pdf/common/pdf_util.cc:PdfBackgroundColor)
// clang-format on

export interface PdfViewerElement {
  $: {
    content: HTMLElement,
    scroller: HTMLElement,
    sizer: HTMLElement,
    toolbar: ViewerToolbarElement,
  };
}

export class PdfViewerElement extends PdfViewerBaseElement {
  static get is() {
    return 'pdf-viewer';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      // from PdfViewerBaseElement
      showErrorDialog: {type: Boolean},
      strings: {type: Object},

      attachments_: {type: Array},
      bookmarks_: {type: Array},
      clockwiseRotations_: {type: Number},

      /** The number of pages in the PDF document. */
      docLength_: {type: Number},
      documentHasFocus_: {type: Boolean},

      documentMetadata_: {type: Object},

      embedded_: {type: Boolean},
      fileName_: {type: String},
      hasEdits_: {type: Boolean},

      formFieldFocus_: {type: String},

      /** The current loading progress of the PDF document (0 - 100). */
      loadProgress_: {type: Number},

      /** The number of the page being viewed (1-based). */
      pageNo_: {type: Number},

      showPasswordDialog_: {type: Boolean},
      showPropertiesDialog_: {type: Boolean},
      sidenavCollapsed_: {type: Boolean},

      title_: {type: String},
      twoUpViewEnabled_: {type: Boolean},

      viewportZoom_: {type: Number},
      zoomBounds_: {type: Object},
    };
  }

  beepCount: number = 0;
  protected accessor attachments_: Attachment[] = [];
  protected accessor bookmarks_: Bookmark[] = [];
  private caretBrowsingEnabled_: boolean = false;
  protected accessor clockwiseRotations_: number = 0;
  protected accessor docLength_: number = 0;
  protected accessor documentHasFocus_: boolean = false;
  protected accessor documentMetadata_: DocumentMetadata = {
    author: '',
    canSerializeDocument: false,
    creationDate: '',
    creator: '',
    fileSize: '',
    keywords: '',
    linearized: false,
    modDate: '',
    pageSize: '',
    producer: '',
    subject: '',
    title: '',
    version: '',
  };
  protected accessor embedded_: boolean = false;
  protected accessor fileName_: string = '';
  protected accessor hasEdits_: boolean = false;
  protected accessor formFieldFocus_: FormFieldFocusType =
      FormFieldFocusType.NONE;
  protected accessor loadProgress_: number = 0;
  private navigator_: PdfNavigator|null = null;
  protected accessor pageNo_: number = 0;
  private pluginController_: PluginController = PluginController.getInstance();
  private vimbrowserHintOverlay_: HTMLElement|null = null;
  private vimbrowserHintScrollTarget_: HTMLElement|null = null;
  private vimbrowserHintLinkLayer_: HTMLElement = document.createElement('div');
  /** The page range whose links were last requested, or empty if none. */
  private vimbrowserHintPages_: string = '';
  private vimbrowserHintOverlayUpdateRequest_: number|null = null;
  private vimbrowserPdfScrollByHook_:
      ((dy: number, instant?: boolean) => boolean)|null = null;
  private vimbrowserSmoothScrollAnimationRequest_: number|null = null;
  private vimbrowserSmoothScrollDy_: number = 0;
  private vimbrowserSmoothScrollLastTimestamp_: number|null = null;
  private vimbrowserSmoothScrollSubpixelY_: number = 0;
  protected accessor showPasswordDialog_: boolean = false;
  protected accessor showPropertiesDialog_: boolean = false;
  protected accessor sidenavCollapsed_: boolean;

  protected accessor title_: string = '';
  protected toolbarEnabled_: boolean = false;
  protected accessor twoUpViewEnabled_: boolean = false;
  protected accessor viewportZoom_: number = 1;
  protected accessor zoomBounds_: ZoomBounds = {min: 0, max: 0};

  constructor() {
    super();

    // TODO(dpapad): Add tests after crbug.com/1111459 is fixed.
    this.sidenavCollapsed_ = Boolean(Number.parseInt(
        LocalStorageProxyImpl.getInstance().getItem(
            LOCAL_STORAGE_SIDENAV_COLLAPSED_KEY)!,
        10));
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);

    if (changedProperties.has('showErrorDialog') && this.showErrorDialog) {
      this.onErrorDialog_();
    }
  }

  getBackgroundColor(): number {
    return BACKGROUND_COLOR;
  }

  setPluginSrc(plugin: HTMLEmbedElement) {
    plugin.src = this.browserApi!.getStreamInfo().streamUrl;
  }

  init(browserApi: BrowserApi) {
    this.initInternal(
        browserApi, this.$.scroller, this.$.sizer, this.$.content);

    this.fileName_ = getFilenameFromURL(this.originalUrl);
    this.title_ = this.fileName_;

    assert(this.paramsParser);
    this.toolbarEnabled_ =
        this.paramsParser.shouldShowToolbar(this.originalUrl);
    if (this.toolbarEnabled_) {
      this.$.toolbar.hidden = false;
    }
    const showSidenav = this.paramsParser.shouldShowSidenav(
        this.originalUrl, this.sidenavCollapsed_);
    this.sidenavCollapsed_ = !showSidenav;

    this.navigator_ = new PdfNavigatorImpl(
        this.originalUrl, this.viewport, this.paramsParser,
        new NavigatorDelegateImpl(browserApi));

    browserApi.events.save.addListener(() => this.onSave_());
    browserApi.events.updateViewport.addListener(
        this.handleMaybeUpdateViewport_.bind(this));

    this.embedded_ = this.browserApi!.getStreamInfo().embedded;

    if (!this.embedded_) {
      // Give the full page PDF viewer focus so it can handle keyboard events
      // immediately.
      window.focus();
    }

    this.ensureVimbrowserHintOverlay_();
    this.installVimbrowserPdfHooks_();
  }

  handleKeyEvent(e: KeyboardEvent) {
    if (shouldIgnoreKeyEvents() || e.defaultPrevented) {
      return;
    }

    // Let the viewport handle directional key events.
    if (this.viewport.handleDirectionalKeyEvent(
            e, this.formFieldFocus_ !== FormFieldFocusType.NONE,
            this.caretBrowsingEnabled_)) {
      return;
    }

    if (document.fullscreenElement !== null) {
      // Disable zoom shortcuts in Presentation mode.
      // Handle '+' and '-' buttons (both in the numpad and elsewhere).
      if (hasCtrlModifier(e) &&
          (e.key === '=' || e.key === '-' || e.key === '+')) {
        e.preventDefault();
      }

      // Disable further key handling when in Presentation mode.
      return;
    }

    switch (e.key) {
      case 'a':
        // Take over Ctrl+A (but not other combinations like Ctrl-Shift-A).
        // Note that on macOS, "Ctrl" is Command.
        if (hasCtrlModifierOnly(e)) {
          this.pluginController_.selectAll();
          // Since we do selection ourselves.
          e.preventDefault();
        }
        return;
      default:
        break;
    }

    // Handle toolbar related key events.
    this.handleToolbarKeyEvent_(e);
  }

  /**
   * Helper for handleKeyEvent dealing with events that control toolbars.
   */
  private handleToolbarKeyEvent_(e: KeyboardEvent) {
    // TODO: Add handling for additional relevant hotkeys for the new unified
    // toolbar.
    switch (e.key) {
      case '[':
        // Do not use hasCtrlModifierOnly() here, since Command + [ is already
        // taken by the "go back to the previous webpage" action.
        if (hasFixedCtrlModifierOnly(e)) {
          this.rotateCounterclockwise();
        }
        return;
      case '\\':
        // Do not use hasCtrlModifierOnly() here, to match '[' and ']'.
        if (hasFixedCtrlModifierOnly(e)) {
          this.$.toolbar.fitToggle();
        }
        return;
      case ']':
        // Do not use hasCtrlModifierOnly() here, since Command + ] is already
        // taken by the "go forward to the next webpage" action.
        if (hasFixedCtrlModifierOnly(e)) {
          this.rotateClockwise();
        }
        return;
      default:
        break;
    }
  }

  protected onDisplayAnnotationsChanged_(e: CustomEvent<boolean>) {
    assert(this.currentController);
    this.currentController.setDisplayAnnotations(e.detail);
  }

  private async enterPresentationMode_(): Promise<void> {

    const scroller = this.$.scroller;

    this.viewport.saveZoomState();

    await Promise.all([
      eventToPromise('fullscreenchange', scroller),
      scroller.requestFullscreen(),
    ]);

    this.forceFit(FittingType.FIT_TO_HEIGHT);

    // Switch viewport's wheel behavior.
    this.viewport.setPresentationMode(true);

    // Set presentation mode, which restricts the content to read only
    // (e.g. disable forms and links).
    this.pluginController_.setPresentationMode(true);

    // Nothing else to do here. The viewport will be updated as a result
    // of a 'resize' event callback.
  }

  private exitPresentationMode_(): void {
    // Revert back to the normal state when exiting Presentation mode.
    assert(document.fullscreenElement === null);
    this.viewport.setPresentationMode(false);
    this.pluginController_.setPresentationMode(false);

    // Ensure that directional keys still work after exiting.
    this.shadowRoot.querySelector('embed')!.focus();

    // Set zoom back to original zoom before presentation mode.
    this.viewport.restoreZoomState();

  }

  protected async onPresentClick_() {
    await this.enterPresentationMode_();

    // When fullscreen changes, it means that the user exited Presentation
    // mode.
    await eventToPromise('fullscreenchange', this.$.scroller);

    this.exitPresentationMode_();
  }

  protected onPropertiesClick_() {
    assert(!this.showPropertiesDialog_);
    this.showPropertiesDialog_ = true;
  }

  protected onPropertiesDialogClose_() {
    assert(this.showPropertiesDialog_);
    this.showPropertiesDialog_ = false;
  }

  /**
   * Changes two up view mode for the controller. Controller will trigger
   * layout update later, which will update the viewport accordingly.
   */
  protected onTwoUpViewChanged_(e: CustomEvent<boolean>) {
    const twoUpViewEnabled = e.detail;
    assert(this.currentController);
    this.currentController.setTwoUpView(twoUpViewEnabled);
  }

  /**
   * Moves the viewport to a point in a page. Called back after a
   * 'transformPagePointReply' is returned from the plugin.
   * @param page The index of the page to go to. zero-based.
   * @param message Message received from the plugin containing the x and y to
   *     navigate to in screen coordinates.
   */
  private goToPageAndXy_(page: number, message: Point) {
    this.viewport.goToPageAndXy(page, message.x, message.y);
  }

  /** @return The bookmarks. Used for testing. */
  get bookmarks(): Bookmark[] {
    return this.bookmarks_;
  }

  /** @return The title. Used for testing. */
  get pdfTitle(): string {
    return this.title_;
  }

  override setLoadState(loadState: LoadState) {
    super.setLoadState(loadState);
    if (loadState === LoadState.FAILED) {
      this.closePasswordDialog_();
    }
  }

  override updateProgress(progress: number) {
    if (this.toolbarEnabled_) {
      this.loadProgress_ = progress;
    }
    super.updateProgress(progress);

    this.scheduleVimbrowserHintOverlayUpdate_();

    // Text fragment directives should be handled after the document is set to
    // finished loading.
    if (progress === 100) {
      this.maybeRenderTextDirectiveHighlights_(this.originalUrl);
    }
  }

  protected onErrorDialog_() {
    if (this.embedded_) {
      return;
    }

    const errorDialog = this.shadowRoot.querySelector<ViewerErrorDialogElement>(
        '#error-dialog')!;
    errorDialog.reloadFn = () => {
      this.browserApi!.reload();
    };
  }

  private closePasswordDialog_() {
    const passwordDialog =
        this.shadowRoot.querySelector<ViewerPasswordDialogElement>(
            '#password-dialog')!;
    if (passwordDialog) {
      passwordDialog.close();
    }
  }

  protected onPasswordDialogClose_() {
    this.showPasswordDialog_ = false;
  }

  /**
   * An event handler for handling password-submitted events. These are fired
   * when an event is entered into the password dialog.
   * @param event A password-submitted event.
   */
  protected onPasswordSubmitted_(event: CustomEvent<{password: string}>) {
    this.pluginController_.getPasswordComplete(event.detail.password);
  }

  updateUiForViewportChange() {
    // Update toolbar elements.
    this.clockwiseRotations_ = this.viewport.getClockwiseRotations();
    this.pageNo_ = this.viewport.getMostVisiblePage() + 1;
    this.twoUpViewEnabled_ = this.viewport.twoUpViewEnabled();

    assert(this.currentController);
    this.currentController.viewportChanged();
    this.scheduleVimbrowserHintOverlayUpdate_();
  }

  private ensureVimbrowserHintOverlay_(): HTMLElement {
    if (this.vimbrowserHintOverlay_) {
      return this.vimbrowserHintOverlay_;
    }

    const overlay = document.createElement('div');
    overlay.id = 'vimbrowser-pdf-hint-overlay';
    overlay.setAttribute('aria-hidden', 'true');
    overlay.style.position = 'absolute';
    overlay.style.left = '0';
    overlay.style.top = '0';
    overlay.style.width = '100%';
    overlay.style.height = '100%';
    overlay.style.pointerEvents = 'none';
    overlay.style.zIndex = '1';
    // Targets outside the plugin must not be clickable or extend the scroller.
    overlay.style.overflow = 'clip';
    this.$.content.appendChild(overlay);

    const layer = this.vimbrowserHintLinkLayer_;
    layer.style.position = 'absolute';
    layer.style.left = '0';
    layer.style.top = '0';
    layer.style.transformOrigin = '0 0';
    this.vimbrowserHintOverlay_ = overlay;
    return overlay;
  }

  private updateVimbrowserHintOverlayGeometry_(overlay: HTMLElement) {
    const plugin =
        this.shadowRoot.querySelector<HTMLEmbedElement>('#plugin');
    if (!plugin) {
      overlay.style.left = '0';
      overlay.style.top = '0';
      overlay.style.width = '100%';
      overlay.style.height = '100%';
      return;
    }

    // The <embed> can be horizontally centered inside #content when the document
    // is narrower than the available viewport. Anchor the overlay to the actual
    // embed box so hint labels land on the painted PDF pixels.
    const contentRect = this.$.content.getBoundingClientRect();
    const pluginRect = plugin.getBoundingClientRect();
    overlay.style.left = `${pluginRect.left - contentRect.left}px`;
    overlay.style.top = `${pluginRect.top - contentRect.top}px`;
    overlay.style.width = `${pluginRect.width}px`;
    overlay.style.height = `${pluginRect.height}px`;
  }

  private getVimbrowserPdfDocumentHorizontalOffset_(): number {
    const scrollbarWidth = this.viewport.documentHasScrollbars().vertical ?
        this.viewport.scrollbarWidth :
        0;
    const viewportContentWidth = this.viewport.size.width - scrollbarWidth;
    const unusedWidth = viewportContentWidth - this.viewport.contentSize.width;
    return unusedWidth > 0 ? unusedWidth / 2 : 0;
  }

  private ensureVimbrowserHintScrollTarget_(): HTMLElement {
    if (this.vimbrowserHintScrollTarget_) {
      return this.vimbrowserHintScrollTarget_;
    }

    const element = document.createElement('div');
    element.id = 'vimbrowser-pdf-scroll-target';
    element.setAttribute('aria-label', 'PDF document');
    element.setAttribute('data-vimbrowser-pdf-scroll-target', '1');
    element.setAttribute('tabindex', '-1');
    element.style.position = 'absolute';
    element.style.left = '0';
    element.style.top = '0';
    element.style.width = '100%';
    element.style.height = '100%';
    element.style.margin = '0';
    element.style.padding = '0';
    element.style.border = '0';
    element.style.background = 'rgba(255, 255, 255, 0.001)';
    element.style.outline = 'none';
    element.style.pointerEvents = 'none';
    element.style.zIndex = '0';
    this.vimbrowserHintScrollTarget_ = element;
    return element;
  }

  private installVimbrowserPdfHooks_() {
    if (!this.vimbrowserPdfScrollByHook_) {
      this.vimbrowserPdfScrollByHook_ =
          (dy: number, instant: boolean = false) =>
              this.vimbrowserScrollBy_(dy, instant);
    }
    (window as VimbrowserPdfWindow).__vimbrowserPdfScrollBy =
        this.vimbrowserPdfScrollByHook_;
  }

  private findVimbrowserScrollTarget_(root: ParentNode): Element|null {
    const direct = root.querySelector('[data-vimbrowser-scroll-target]');
    if (direct) {
      return direct;
    }

    for (const element of root.querySelectorAll('*')) {
      const shadowRoot = (element as HTMLElement).shadowRoot;
      if (!shadowRoot) {
        continue;
      }
      const nested = this.findVimbrowserScrollTarget_(shadowRoot);
      if (nested) {
        return nested;
      }
    }
    return null;
  }

  private isVimbrowserPdfViewportTarget_(element: Element): boolean {
    return element === this.vimbrowserHintScrollTarget_ ||
        element === this.$.scroller || element === this.$.content ||
        element === this.$.sizer || element.id === 'vimbrowser-pdf-scroll-target';
  }

  private vimbrowserCancelSmoothScroll_() {
    if (this.vimbrowserSmoothScrollAnimationRequest_ !== null) {
      window.cancelAnimationFrame(this.vimbrowserSmoothScrollAnimationRequest_);
      this.vimbrowserSmoothScrollAnimationRequest_ = null;
    }
    this.vimbrowserSmoothScrollDy_ = 0;
    this.vimbrowserSmoothScrollSubpixelY_ = 0;
    this.vimbrowserSmoothScrollLastTimestamp_ = null;
  }

  private vimbrowserScheduleSmoothScrollTick_() {
    if (this.vimbrowserSmoothScrollAnimationRequest_ !== null) {
      return;
    }
    this.vimbrowserSmoothScrollAnimationRequest_ =
        window.requestAnimationFrame(timestamp => {
          this.vimbrowserSmoothScrollAnimationRequest_ = null;
          this.vimbrowserTickSmoothScroll_(timestamp);
        });
  }

  private vimbrowserTickSmoothScroll_(timestamp: number) {
    if (Math.abs(this.vimbrowserSmoothScrollDy_) < 0.01) {
      this.vimbrowserCancelSmoothScroll_();
      return;
    }

    if (this.vimbrowserSmoothScrollLastTimestamp_ === null) {
      this.vimbrowserSmoothScrollLastTimestamp_ = timestamp;
    }
    const elapsed = timestamp - this.vimbrowserSmoothScrollLastTimestamp_;
    this.vimbrowserSmoothScrollLastTimestamp_ = timestamp;
    const dt = Math.max(1.0, elapsed);
    const effectiveFactor = 1.0 - Math.pow(
        1.0 - VIMBROWSER_PDF_SMOOTH_SCROLL_FACTOR, dt / 16.0);

    const fracStepY = this.vimbrowserSmoothScrollDy_ * effectiveFactor;
    this.vimbrowserSmoothScrollSubpixelY_ += fracStepY;
    const stepY = Math.trunc(this.vimbrowserSmoothScrollSubpixelY_);
    this.vimbrowserSmoothScrollSubpixelY_ -= stepY;
    this.vimbrowserSmoothScrollDy_ -= fracStepY;

    if (stepY !== 0) {
      this.viewport.scrollBy({x: 0, y: stepY});
      this.scheduleVimbrowserHintOverlayUpdate_();
    }

    if (Math.abs(this.vimbrowserSmoothScrollDy_) < 0.01) {
      this.vimbrowserCancelSmoothScroll_();
      return;
    }
    this.vimbrowserScheduleSmoothScrollTick_();
  }

  private vimbrowserScrollBy_(dy: number, instant: boolean = false): boolean {
    const amount = Number(dy);
    if (!Number.isFinite(amount) || !this.currentController) {
      return false;
    }

    const marker = this.shadowRoot ?
        this.findVimbrowserScrollTarget_(this.shadowRoot) :
        null;
    if (marker && !this.isVimbrowserPdfViewportTarget_(marker)) {
      // A different viewer widget (for example the thumbnails side panel) was
      // selected with scrollable hints. Let the normal CEF wheel path handle it.
      return false;
    }

    if (instant) {
      this.vimbrowserCancelSmoothScroll_();
      this.viewport.scrollBy({x: 0, y: amount});
      this.scheduleVimbrowserHintOverlayUpdate_();
      return true;
    }

    const wasScrolling = this.vimbrowserSmoothScrollAnimationRequest_ !== null ||
        this.vimbrowserSmoothScrollLastTimestamp_ !== null;
    this.vimbrowserSmoothScrollDy_ += amount;
    if (!wasScrolling) {
      this.vimbrowserSmoothScrollSubpixelY_ = 0;
      this.vimbrowserSmoothScrollLastTimestamp_ = performance.now();
      this.vimbrowserTickSmoothScroll_(this.vimbrowserSmoothScrollLastTimestamp_);
    } else {
      this.vimbrowserScheduleSmoothScrollTick_();
    }
    return true;
  }

  private scheduleVimbrowserHintOverlayUpdate_() {
    if (this.vimbrowserHintOverlayUpdateRequest_ !== null) {
      return;
    }
    this.vimbrowserHintOverlayUpdateRequest_ = window.requestAnimationFrame(() => {
      this.vimbrowserHintOverlayUpdateRequest_ = null;
      this.updateVimbrowserHintOverlay_();
    });
  }

  /**
   * Moves the link targets with the document. They are only rebuilt when a
   * different set of pages is in view, so scrolling within it is one transform.
   */
  private async updateVimbrowserHintOverlay_() {
    const overlay = this.ensureVimbrowserHintOverlay_();
    this.updateVimbrowserHintOverlayGeometry_(overlay);
    if (this.loadProgress_ !== 100 || !this.currentController) {
      overlay.replaceChildren();
      this.vimbrowserHintPages_ = '';
      return;
    }

    const layer = this.vimbrowserHintLinkLayer_;
    if (!layer.isConnected) {
      overlay.replaceChildren(this.ensureVimbrowserHintScrollTarget_(), layer);
    }
    const {x, y} = this.viewport.position;
    const left = this.getVimbrowserPdfDocumentHorizontalOffset_() - x;
    layer.style.transform =
        `translate(${left}px, ${-y}px) scale(${this.viewport.getZoom()})`;

    const range = this.viewport.getVisiblePageRange();
    if (!range) {
      return;
    }
    const pages = `${range.first}-${range.last}`;
    if (pages === this.vimbrowserHintPages_) {
      return;
    }
    this.vimbrowserHintPages_ = pages;
    const {links} = await this.pluginController_.getVimbrowserHintLinks(
        range.first, range.last);
    if (pages === this.vimbrowserHintPages_) {
      layer.replaceChildren(
          ...links.map(link => this.createVimbrowserHintLinkElement_(link)));
    }
  }

  private createVimbrowserHintLinkElement_(link: VimbrowserHintLink): HTMLElement {
    const element = document.createElement('button');
    element.type = 'button';
    element.className = 'vimbrowser-pdf-link-hint-target';
    element.setAttribute('aria-label', 'PDF link');
    element.style.position = 'absolute';
    element.style.left = `${link.x}px`;
    element.style.top = `${link.y}px`;
    element.style.width = `${link.width}px`;
    element.style.height = `${link.height}px`;
    element.style.margin = '0';
    element.style.padding = '0';
    element.style.border = '0';
    element.style.background = 'rgba(255, 255, 255, 0.001)';
    element.style.cursor = 'pointer';
    element.style.pointerEvents = 'auto';
    element.style.zIndex = '1';
    element.addEventListener('click', event => {
      event.preventDefault();
      event.stopPropagation();
      this.pluginController_.activateVimbrowserHintLink(
          link.pageIndex, link.linkIndex,
          this.getVimbrowserHintLinkDisposition_(event));
    });
    return element;
  }

  private getVimbrowserHintLinkDisposition_(event: MouseEvent):
      WindowOpenDisposition {
    if (event.button === 1 || event.ctrlKey || event.metaKey) {
      return WindowOpenDisposition.NEW_BACKGROUND_TAB;
    }
    if (event.shiftKey) {
      return WindowOpenDisposition.NEW_FOREGROUND_TAB;
    }
    return WindowOpenDisposition.CURRENT_TAB;
  }

  override handleStrings(strings: LoadTimeDataRaw) {
    super.handleStrings(strings);

    const presetZoomFactors = this.viewport.presetZoomFactors;
    assert(presetZoomFactors.length > 0);
    this.zoomBounds_.min = Math.round(presetZoomFactors[0]! * 100);
    this.zoomBounds_.max =
        Math.round(presetZoomFactors[presetZoomFactors.length - 1]! * 100);

  }

  override handleScriptingMessage(message: MessageEvent<any>) {
    if (super.handleScriptingMessage(message)) {
      return true;
    }

    if (this.delayScriptingMessage(message)) {
      return true;
    }

    switch (message.data.type.toString()) {
      case 'getSelectedText':
        this.pluginController_.getSelectedText().then(
            this.handleSelectedTextReply.bind(this));
        return true;
      case 'selectAll':
        this.pluginController_.selectAll();
        return true;
      default:
        return false;
    }
  }

  handlePluginMessage(e: CustomEvent<MessageData>) {
    const data = e.detail;
    switch (data.type.toString()) {
      case 'attachments':
        const attachmentsData =
            data as unknown as {attachmentsData: Attachment[]};
        this.setAttachments_(attachmentsData.attachmentsData);
        return;
      case 'beep':
        this.handleBeep_();
        return;
      case 'bookmarks':
        const bookmarksData = data as unknown as {bookmarksData: Bookmark[]};
        this.setBookmarks_(bookmarksData.bookmarksData);
        return;
      case 'documentDimensions':
        this.setDocumentDimensions(convertDocumentDimensionsMessage(data));
        return;
      case 'documentFocusChanged':
        const hasFocusData = data as unknown as {hasFocus: boolean};
        this.documentHasFocus_ = hasFocusData.hasFocus;
        return;
      case 'email':
        const emailData = data as unknown as EmailMessageData;
        const href = 'mailto:' + emailData.to + '?cc=' + emailData.cc +
            '&bcc=' + emailData.bcc + '&subject=' + emailData.subject +
            '&body=' + emailData.body;
        this.handleNavigate_(href, WindowOpenDisposition.CURRENT_TAB);
        return;
      case 'formFocusChange':
        const focusedData = convertFormFocusChangeMessage(data);
        this.formFieldFocus_ = focusedData.focused;
        return;
      case 'getPassword':
        this.handlePasswordRequest_();
        return;
      case 'loadProgress':
        const progressData = convertLoadProgressMessage(data);
        this.updateProgress(progressData.progress);
        return;
      case 'metadata':
        const metadataData =
            data as unknown as {metadataData: DocumentMetadata};
        this.setDocumentMetadata_(metadataData.metadataData);
        return;
      case 'navigate':
        const navigateData = data as unknown as NavigateMessageData;
        this.handleNavigate_(navigateData.url, navigateData.disposition);
        return;
      case 'rendererPreferencesUpdated':
        const caretBrowsingEnabledData =
            data as unknown as {caretBrowsingEnabled: boolean};
        this.caretBrowsingEnabled_ =
            caretBrowsingEnabledData.caretBrowsingEnabled;
        return;
      case 'sendKeyEvent':
        const keyEvent = convertSendKeyEventMessage(data);
        keyEvent.fromPlugin = true;
        this.handleKeyEvent(keyEvent);
        return;
      case 'setIsEditing':
        // Editing mode can only be entered once, and cannot be exited.
        this.hasEdits_ = true;
        return;
      case 'touchSelectionOccurred':
        this.sendScriptingMessage({
          type: 'touchSelectionOccurred',
        });
        return;
      default:
        assertNotReached('Unknown message type received: ' + data.type);
    }
  }

  forceFit(view: FittingType): void {
    this.$.toolbar.forceFit(view);
  }

  afterZoom(viewportZoom: number): void {
    this.viewportZoom_ = viewportZoom;
  }

  override setDocumentDimensions(documentDimensions:
                                     DocumentDimensionsMessageData): void {
    super.setDocumentDimensions(documentDimensions);

    // The links moved, even if the same pages are in view.
    this.vimbrowserHintPages_ = '';
    this.scheduleVimbrowserHintOverlayUpdate_();

    // If the document dimensions are received, the password was correct and the
    // password dialog can be dismissed.
    this.closePasswordDialog_();

    if (this.toolbarEnabled_) {
      this.docLength_ = this.documentDimensions!.pageDimensions.length;
    }
  }

  /** Handles a beep request from the current controller. */
  private handleBeep_() {
    // Beeps are annoying, so just track count for now.
    this.beepCount += 1;
  }

  /** Handles a password request from the current controller. */
  private handlePasswordRequest_() {
    // Show the password dialog if it is not already shown. Otherwise, respond
    // to an incorrect password.
    if (!this.showPasswordDialog_) {
      this.showPasswordDialog_ = true;
      this.sendScriptingMessage({type: 'passwordPrompted'});
    } else {
      const passwordDialog =
          this.shadowRoot.querySelector<ViewerPasswordDialogElement>(
              '#password-dialog')!;
      assert(passwordDialog);
      passwordDialog.deny();
    }
  }

  /** Handles a navigation request from the current controller. */
  private handleNavigate_(url: string, disposition: WindowOpenDisposition):
      void {
    this.navigator_!.navigate(url, disposition);
  }

  /** Handles updating viewport params based on the `newUrl` provided. */
  private handleMaybeUpdateViewport_(newUrl: string) {
    assert(this.paramsParser);
    this.paramsParser.getViewportFromUrlParams(newUrl).then(
        params => this.handleUrlParams(params));
    this.maybeRenderTextDirectiveHighlights_(newUrl);
  }

  /** Sets the document attachment data. */
  private setAttachments_(attachments: Attachment[]) {
    this.attachments_ = attachments;
  }

  /** Sets the document bookmarks data. */
  private setBookmarks_(bookmarks: Bookmark[]) {
    this.bookmarks_ = bookmarks;
  }

  /** Sets document metadata from the current controller. */
  private setDocumentMetadata_(metadata: DocumentMetadata) {
    this.documentMetadata_ = metadata;
    this.title_ = this.documentMetadata_.title || this.fileName_;

    // Tab title is updated only when document.title is called in a
    // top-level document (`main_frame` of `WebContents`). For OOPIF PDF viewer,
    // the current document is the child of a top-level document, hence using a
    // private API to set the tab title.
    // NOTE: Title should only be set for full-page PDFs.
    if (!this.embedded_) {
      this.browserApi!.setTitle(this.title_);
    } else {
      document.title = this.title_;
    }

  }

  /**
   * An event handler for when the browser tells the PDF Viewer to perform a
   * save on the attachment at a certain index. Callers of this function must
   * be responsible for checking whether the attachment size is valid for
   * downloading.
   * @param e The event which contains the index of attachment to be downloaded.
   */
  protected async onSaveAttachment_(e: CustomEvent<number>) {
    const index = e.detail;
    assert(this.attachments_[index] !== undefined);
    const size = this.attachments_[index].size;
    assert(size !== -1);

    let dataArray: ArrayBuffer[] = [];
    // If the attachment size is 0, skip requesting the backend to fetch the
    // attachment data.
    if (size !== 0) {
      assert(this.currentController);
      const result = await this.currentController.saveAttachment(index);

      // Cap the PDF attachment size at 100 MB. This cap should be kept in sync
      // with and is also enforced in pdf/pdf_view_web_plugin.h.
      const MAX_FILE_SIZE = 100 * 1000 * 1000;
      const bufView = new Uint8Array(result.dataToSave);
      assert(
          bufView.length <= MAX_FILE_SIZE,
          `File too large to be saved: ${bufView.length} bytes.`);
      assert(
          bufView.length === size,
          `Received attachment size does not match its expected value: ${
              size} bytes.`);

      dataArray = [result.dataToSave];
    }

    const blob = new Blob(dataArray);
    const fileName = this.attachments_[index].name;
    this.downloadBlob_(blob, fileName);
  }

  private onSave_() {
    this.save_(
        this.hasEdits_ ? SaveRequestType.EDITED : SaveRequestType.ORIGINAL);
  }

  protected onToolbarSave_(e: CustomEvent<SaveRequestType>) {
    this.save_(e.detail);
  }

  protected onRotateLeft_() {
    this.rotateCounterclockwise();
  }

  protected onChangePage_(e: CustomEvent<ChangePageDetail>) {
    this.viewport.goToPage(e.detail.page);
  }

  protected onChangePageAndXy_(e: CustomEvent<ChangePageAndXyDetail>) {
    const point = this.viewport.convertPageToScreen(e.detail.page, e.detail);
    this.goToPageAndXy_(e.detail.page, point);
  }

  protected onNavigate_(e: CustomEvent<NavigateDetail>) {
    const disposition = e.detail.newtab ?
        WindowOpenDisposition.NEW_BACKGROUND_TAB :
        WindowOpenDisposition.CURRENT_TAB;
    this.navigator_!.navigate(e.detail.uri, disposition);
  }

  protected onSidenavToggleClick_() {
    this.sidenavCollapsed_ = !this.sidenavCollapsed_;

    // Workaround for crbug.com/1119944, so that the PDF plugin resizes only
    // once when the sidenav is opened/closed.
    const container = this.shadowRoot.querySelector('#sidenav-container')!;
    if (!this.sidenavCollapsed_) {
      container.classList.add('floating');
      container.addEventListener('transitionend', () => {
        container.classList.remove('floating');
      }, {once: true});
    }

    LocalStorageProxyImpl.getInstance().setItem(
        LOCAL_STORAGE_SIDENAV_COLLAPSED_KEY,
        this.sidenavCollapsed_ ? '1' : '0');
  }

  /**
   * Sends a message to the PDF plugin to highlight the provided text
   * directives if any.
   */
  private maybeRenderTextDirectiveHighlights_(url: string) {
    assert(this.paramsParser);
    const textDirectives = this.paramsParser.getTextFragments(url);
    if (textDirectives.length > 0) {
      this.pluginController_.highlightTextFragments(textDirectives);
    }
  }

  // Use the ordinary browser download path, including its filename checks and
  // user-selected destination. The viewer never receives filesystem access.
  private downloadBlob_(blob: Blob, fileName: string) {
    const anchor = document.createElement('a');
    anchor.download = fileName;
    anchor.href = URL.createObjectURL(blob);
    anchor.click();
    setTimeout(() => URL.revokeObjectURL(anchor.href), 0);
  }

  // Preserve the original response (including POSTs and expiring URLs).
  // Each block becomes a browser-backed Blob before requesting the next one,
  // so no whole-document allocation is required in the JS heap.
  private async saveOriginal_(): Promise<void> {
    const type = SaveRequestType.ORIGINAL;
    const controller = this.pluginController_;
    const {fileName} = await controller.getSuggestedFileName(type);
    const blocks: Blob[] = [];
    let total = 0;
    let offset = 0;
    do {
      // LINT.IfChange(MaxSaveBufferSize)
      const MAX_SAVE_BUFFER_SIZE = 16 * 1000 * 1000;
      // LINT.ThenChange(//pdf/pdf_view_web_plugin.cc:MaxSaveBufferSize)
      const size = Math.min(total - offset, MAX_SAVE_BUFFER_SIZE);
      const result = await controller.getSaveDataBlock(type, offset, size);
      if (offset === 0) {
        total = result.totalFileSize;
        verifyPdfHeader(result.dataToSave);
      }
      const length = result.dataToSave.byteLength;
      assert(total === result.totalFileSize && length > 0 &&
             length <= total - offset && length <= MAX_SAVE_BUFFER_SIZE);
      blocks.push(new Blob([result.dataToSave]));
      offset += length;
    } while (offset < total);
    this.downloadPdf_(new Blob(blocks, {type: 'application/pdf'}), fileName);
  }

  private downloadPdf_(blob: Blob, fileName: string) {
    this.downloadBlob_(
        blob, fileName.toLowerCase().endsWith('.pdf') ? fileName :
                                                      fileName + '.pdf');
  }

  /**
   * Saves the current PDF document to disk.
   */
  private async save_(requestType: SaveRequestType) {
    assert(this.currentController);
    if (requestType === SaveRequestType.ORIGINAL) {
      try {
        await this.saveOriginal_();
        return;
      } catch {
        // PDFium cannot provide blocks for all documents (e.g. > INT_MAX).
        // Retain the native SaveFrame path for those URLs.
      }
    }

    const result = await this.currentController.save(requestType);
    if (result === null) {
      // The content controller handled the save internally.
      return;
    }

    this.downloadPdf_(
        new Blob([result.dataToSave], {type: 'application/pdf'}),
        result.fileName);
  }

  /** @return Whether the PDF contents are rotated. */
  protected isRotated_(): boolean {
    return this.clockwiseRotations_ !== 0;
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'pdf-viewer': PdfViewerElement;
  }
  interface Window {
    showSaveFilePicker(opts: unknown): Promise<FileSystemFileHandle>;
  }
}

customElements.define(PdfViewerElement.is, PdfViewerElement);
