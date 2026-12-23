// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/icons.html.js';

import type {CrActionMenuElement} from 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import {AnchorAlignment} from 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import type {CrIconButtonElement} from 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import {assertNotReached} from 'chrome://resources/js/assert.js';
import {PromiseResolver} from 'chrome://resources/js/promise_resolver.js';
import type {CrLitElement, PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {SaveRequestType} from '../browser_api.js';

type Constructor<T> = new (...args: any[]) => T;

export const ViewerSaveControlsMixin = <T extends Constructor<CrLitElement>>(
    superClass: T): T&Constructor<ViewerSaveControlsMixinInterface> => {
  class ViewerSaveControlsMixin extends superClass implements
      ViewerSaveControlsMixinInterface {
    static get properties() {
      return {
        hasEdits: {type: Boolean},
        isFormFieldFocused: {type: Boolean},
      };
    }

    accessor hasEdits: boolean = false;
    accessor isFormFieldFocused: boolean = false;
    private waitForFormFocusChange_: PromiseResolver<boolean>|null = null;

    override updated(changedProperties: PropertyValues<this>) {
      super.updated(changedProperties);

      if (changedProperties.has('isFormFieldFocused') &&
          this.waitForFormFocusChange_ !== null) {
        // Resolving the promise in updated(), since this can trigger
        // showSaveMenu() which accesses the element's DOM.
        this.waitForFormFocusChange_.resolve(this.hasEdits);
        this.waitForFormFocusChange_ = null;
      }
    }

    /**
     * @return Promise that resolves to whether the PDF has edits.
     */
    private waitForEdits_(): Promise<boolean> {
      if (this.hasEdits) {
        return Promise.resolve(true);
      }
      if (!this.isFormFieldFocused) {
        return Promise.resolve(false);
      }
      this.waitForFormFocusChange_ = new PromiseResolver();
      return this.waitForFormFocusChange_.promise;
    }

    /**
     * Subclasses should override this method to return the appropriate
     * CrActionMenuElement.
     */
    getMenu(): CrActionMenuElement {
      assertNotReached();
    }

    /**
     * Subclasses should override this method to return the appropriate
     * CrIconButtonElement.
     */
    getSaveButton(): CrIconButtonElement {
      assertNotReached();
    }

    /**
     * Subclasses should override this method to return the appropriate save
     * event type.
     */
    getSaveEventType(): string {
      assertNotReached();
    }

    onSaveClick() {
      this.waitForEdits_().then(hasEdits => {
        if (this.shouldShowSaveMenuOnSaveClick(hasEdits)) {
          this.showSaveMenu_();
        } else {
          this.dispatchSaveEvent_(SaveRequestType.ORIGINAL);
        }
      });
    }

    onSaveEditedClick() {
      this.getMenu().close();

      this.dispatchSaveEvent_(SaveRequestType.EDITED);
    }

    onSaveOriginalClick() {
      this.dispatchSaveEvent_(SaveRequestType.ORIGINAL);
      this.getMenu().close();
    }

    /**
     * Subclasses can override this method to control whether the save menu
     * should be shown.
     */
    shouldShowSaveMenuOnSaveClick(hasEdits: boolean): boolean {
      return hasEdits;
    }

    private dispatchSaveEvent_(type: SaveRequestType) {
      this.fire(this.getSaveEventType(), type);
    }

    private showSaveMenu_() {
      this.getMenu().showAt(this.getSaveButton(), {
        anchorAlignmentX: AnchorAlignment.CENTER,
      });
      // For tests
      this.dispatchEvent(new CustomEvent(
          'save-menu-shown-for-testing', {bubbles: true, composed: true}));
    }

    /**
     * @return The value for the aria-haspopup attribute for the button.
     */
    getAriaHasPopup(): string {
      return this.hasEdits ? 'menu' : 'false';
    }
  }
  return ViewerSaveControlsMixin;
};

export interface ViewerSaveControlsMixinInterface {
  hasEdits: boolean;
  isFormFieldFocused: boolean;
  getAriaHasPopup(): string;
  getMenu(): CrActionMenuElement;
  getSaveButton(): CrIconButtonElement;
  getSaveEventType(): string;
  onSaveClick(): void;
  onSaveEditedClick(): void;
  onSaveOriginalClick(): void;
  shouldShowSaveMenuOnSaveClick(hasEdits: boolean): boolean;
}
