// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import type {LoadTimeDataRaw} from 'chrome://resources/js/load_time_data.js';

import type {ViewerHostRemote, ViewerInfo} from 'chrome://resources/mojo/components/pdf/common/pdf_viewer.mojom-webui.js';
import {LinkTarget, ViewerClientCallbackRouter, ViewerHost} from 'chrome://resources/mojo/components/pdf/common/pdf_viewer.mojom-webui.js';

export enum ZoomBehavior {
  NONE = 0,
  MANAGE = 1,
  PROPAGATE_PARENT = 2,
}

// Keep in sync with pdf/mojom/pdf.mojom.
export enum SaveRequestType {
  ANNOTATION = 'ANNOTATION',
  ORIGINAL = 'ORIGINAL',
  EDITED = 'EDITED',
  SEARCHIFIED = 'SEARCHIFIED',
}

/** Exactly one channel per viewer document. No tab IDs or extension events. */
export class BrowserApi {
  constructor(
      private info_: ViewerInfo, private host_: ViewerHostRemote,
      readonly events: ViewerClientCallbackRouter) {}

  getStreamInfo(): ViewerInfo {
    return this.info_;
  }

  getStrings(): LoadTimeDataRaw {
    return JSON.parse(this.info_.stringsJson);
  }

  navigateInCurrentTab(url: string) {
    this.host_.navigate(url, LinkTarget.kCurrent);
  }

  navigateInNewTab(url: string, active: boolean) {
    this.host_.navigate(
        url, active ? LinkTarget.kForeground : LinkTarget.kBackground);
  }

  navigateInNewWindow(url: string) {
    this.host_.navigate(url, LinkTarget.kWindow);
  }

  reload() {
    this.host_.reload();
  }

  setTitle(title: string) {
    this.host_.setTitle(title);
  }

  async setZoom(zoom: number): Promise<void> {
    await this.host_.setZoom(zoom);
  }

  getDefaultZoom(): number {
    return this.info_.defaultZoom;
  }

  getInitialZoom(): number {
    return this.info_.initialZoom;
  }

  getZoomBehavior(): ZoomBehavior {
    if (!this.info_.hasZoomController) {
      return ZoomBehavior.NONE;
    }
    return this.info_.embedded ? ZoomBehavior.PROPAGATE_PARENT :
                                 ZoomBehavior.MANAGE;
  }

  addZoomEventListener(listener: (newZoom: number) => void) {
    this.events.zoomChanged.addListener(listener);
  }
}

export async function createBrowserApi(): Promise<BrowserApi> {
  const host = ViewerHost.getRemote();
  const events = new ViewerClientCallbackRouter();
  const {info} = await host.initialize(events.$.bindNewPipeAndPassRemote());
  return new BrowserApi(info, host, events);
}
