// Served from loopback so secure-context checks cannot hide leaked APIs.
async function check({dawn, requireGL}) {
  const errors = [], gl = [];
  const expect = (ok, label) => { if (!ok) errors.push(label); };
  expect(isSecureContext, "insecure test origin");
  for (const key of ["setAppBadge", "clearAppBadge", "share", "canShare", "getInstalledRelatedApps",
                     "install", "subApps", "windowControlsOverlay"]) {
    expect(!(key in navigator), "navigator." + key);
  }
  if ("document" in self) {
    for (const key of ["onbeforeinstallprompt", "onappinstalled", "BeforeInstallPromptEvent",
                       "SubApps", "LaunchQueue", "LaunchParams", "launchQueue", "WindowControlsOverlay",
                       "HTMLInstallElement", "maximize", "minimize", "restore", "setResizable"]) {
      expect(!(key in self), "window." + key);
    }
    expect(document.createElement("install") instanceof HTMLUnknownElement, "install tag");
    expect("showPicker" in HTMLInputElement.prototype, "file picker");
    expect("get" in navigator.credentials && "IdentityCredential" in self, "FedCM");
    expect("documentPictureInPicture" in self, "document PiP");
    expect("getUserMedia" in navigator.mediaDevices, "media devices");
  }
  for (const key of ["PushManager", "PushSubscription", "PushEvent", "PushMessageData"]) {
    expect(!(key in self), key);
  }
  expect(!("pushManager" in ServiceWorkerRegistration.prototype), "registration.pushManager");
  if ("document" in self) {
    expect(typeof Notification.requestPermission === "function", "notifications");
    await navigator.serviceWorker.register("/sw.js");
    const reg = await navigator.serviceWorker.ready;
    const channel = new MessageChannel();
    const response = new Promise(resolve => { channel.port1.onmessage = e => resolve(e.data); });
    reg.active.postMessage(null, [channel.port2]);
    const sw = await response;
    expect(!sw.push && !sw.badge, "service worker push or badge");
    expect(sw.notifications && sw.cache, "service worker notification or cache APIs");
    await reg.unregister();
    try {
      await navigator.permissions.query({name: "push", userVisibleOnly: true});
      errors.push("push permission descriptor");
    } catch (error) {
      expect(error instanceof TypeError, "wrong push permission exception");
    }
  }
  expect(("gpu" in navigator) === dawn, "navigator.gpu");
  for (const key of ["GPU", "GPUDevice", "GPUCanvasContext", "GPUTexture", "GPUBufferUsage"]) {
    expect((key in self) === dawn, key);
  }
  if (dawn) {
    const adapter = await navigator.gpu.requestAdapter();
    expect(adapter, "Mac WebGPU adapter");
    if (adapter) {
      const device = await adapter.requestDevice();
      const buffer = device.createBuffer({size: 4, usage: GPUBufferUsage.COPY_DST});
      device.queue.writeBuffer(buffer, 0, new Uint32Array([42]));
      await device.queue.onSubmittedWorkDone();
      buffer.destroy();
      device.destroy();
    }
  }
  const factories = {offscreen: () => new OffscreenCanvas(4, 4)};
  if ("document" in self) factories.html = () => document.createElement("canvas");
  for (const [kind, canvas] of Object.entries(factories)) {
    const surface = canvas();
    const gpu = surface.getContext("webgpu");
    expect(dawn ? gpu instanceof GPUCanvasContext : gpu === null, kind + " WebGPU");
    const two = (dawn ? canvas() : surface).getContext("2d");
    if (!dawn) {
      for (const op of ["transferToGPUTexture", "transferBackFromGPUTexture", "getTextureFormat"]) {
        expect(!(op in two), kind + " leaked " + op);
      }
    }
    two.fillStyle = "#123456";
    two.fillRect(0, 0, 1, 1);
    expect(two.getImageData(0, 0, 1, 1).data.join() === "18,52,86,255", kind + " 2D");
    expect(canvas().getContext("bitmaprenderer") instanceof ImageBitmapRenderingContext,
           kind + " bitmaprenderer");
    for (const [id, type] of [["webgl", WebGLRenderingContext], ["webgl2", WebGL2RenderingContext]]) {
      const ctx = canvas().getContext(id);
      if (!ctx) {
        expect(!requireGL, kind + " " + id + " driver unavailable");
        continue;
      }
      const pixels = new Uint8Array(4);
      ctx.clearColor(0, 1, 0, 1);
      ctx.clear(ctx.COLOR_BUFFER_BIT);
      ctx.readPixels(0, 0, 1, 1, ctx.RGBA, ctx.UNSIGNED_BYTE, pixels);
      expect(ctx instanceof type && pixels.join() === "0,255,0,255", kind + " " + id);
      gl.push(kind + " " + id);
    }
  }
  return {errors, gl};
}

if ("document" in self) {
  (async () => {
    const windowResult = await check(settings);
    const worker = new Worker("/test.js");
    const workerResult = await new Promise((resolve, reject) => {
      worker.onerror = e => reject(Error(e.message));
      worker.onmessage = e => resolve(e.data);
      worker.postMessage(settings);
    });
    worker.terminate();
    return {ok: !windowResult.errors.length && !workerResult.errors.length, windowResult, workerResult};
  })().catch(error => ({ok: false, error: String(error), stack: error.stack}))
    .then(report => fetch("/result", {method: "POST", body: JSON.stringify(report)}));
} else if (location.pathname === "/sw.js") {
  onmessage = event => event.waitUntil((async () => {
    const cache = await caches.open("blink-test");
    await cache.put("/item", new Response("stored"));
    event.ports[0].postMessage({
      push: "onpush" in self || "onpushsubscriptionchange" in self || "PushEvent" in self ||
          "PushSubscriptionChangeEvent" in self || "pushManager" in registration,
      badge: "setAppBadge" in navigator || "clearAppBadge" in navigator,
      notifications: "showNotification" in registration && "onnotificationclick" in self,
      cache: (await (await cache.match("/item")).text()) === "stored",
    });
  })());
} else {
  onmessage = e => check(e.data).then(result => postMessage(result))
      .catch(error => postMessage({errors: [String(error), error.stack]}));
}
