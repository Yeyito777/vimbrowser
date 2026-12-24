// Attribute getters that share one implementation in generated_code_helper.cc,
// js_event_handler.cc and v8_set_return_value.cc.
function checkSharedGetters(expect) {
  const getter = (prototype, name) => Object.getOwnPropertyDescriptor(prototype, name).get;
  const section = document.createElement("tbody");
  expect(section.vAlign === "", "reflected string, missing");
  section.setAttribute("valign", "Top");
  expect(section.vAlign === "Top", "reflected string");
  section.setAttribute("valign", "");
  expect(section.vAlign === "", "reflected string, empty");
  const font = document.createElement("font");
  font.color = null;
  expect(font.color === "" && font.getAttribute("color") === "", "reflected string set to null");
  expect(section.ariaLabel === null, "reflected nullable string, missing");
  section.ariaLabel = "";
  expect(section.ariaLabel === "", "reflected nullable string, empty");
  section.ariaLabel = "name";
  expect(section.ariaLabel === "name" && section.getAttribute("aria-label") === "name",
         "reflected nullable string");
  const input = document.createElement("input");
  expect(input.required === false, "reflected boolean, missing");
  input.setAttribute("required", "");
  expect(input.required === true, "reflected boolean");
  for (const receiver of [document.createElement("div"), document, {}, null]) {
    let error;
    try {
      getter(HTMLTableSectionElement.prototype, "vAlign").call(receiver);
    } catch (e) {
      error = e;
    }
    expect(error instanceof TypeError, "reflected getter on another object");
  }
  const handler = () => {};
  expect(input.onclick === null, "event handler, missing");
  input.onclick = handler;
  expect(input.onclick === handler, "event handler");
  input.onclick = null;
  expect(input.onclick === null, "event handler, removed");
  // A new wrapper belongs to the realm of the object it was read from.
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const inner = frame.contentWindow;
  frame.contentDocument.body.innerHTML = "<p></p>";
  const paragraph = getter(Node.prototype, "firstChild").call(frame.contentDocument.body);
  expect(paragraph instanceof inner.HTMLParagraphElement && !(paragraph instanceof HTMLElement),
         "realm of a new wrapper");
  expect(paragraph === frame.contentDocument.querySelector("p"), "one wrapper per object");
  expect(getter(HTMLElement.prototype, "style").call(paragraph) instanceof inner.CSSStyleDeclaration,
         "realm of a new wrapper, second getter");
  frame.remove();
}

// interactivity: auto in a page's styles must not undo [inert].
function checkInert(expect) {
  const style = document.createElement("style");
  style.textContent = ".page { interactivity: auto !important }";
  const box = document.createElement("div");
  box.innerHTML = `<div><button class="page">free</button></div>
    <div inert class="page" style="interactivity: auto"><button>held</button></div>
    <button inert class="page" style="interactivity: auto !important">held</button>`;
  document.body.append(style, box);
  const [free, child, itself] = box.querySelectorAll("button");
  const hit = button => {
    button.scrollIntoView();
    const r = button.getBoundingClientRect();
    return document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2) === button;
  };
  for (const [button, active, name] of [[free, true, "button outside [inert]"],
                                        [child, false, "button in [inert]"], [itself, false, "[inert] button"]]) {
    button.focus();
    expect((document.activeElement === button) === active, name + ", focus");
    expect(hit(button) === active, name + ", hit test");
    button.blur();
  }
  box.remove();
  style.remove();
}

// Served from loopback so secure-context checks cannot hide leaked APIs.
async function check({dawn, requireGL, decodeHistory}) {
  const errors = [], gl = [];
  let playbackQuality;
  const expect = (ok, label) => { if (!ok) errors.push(label); };
  expect(isSecureContext, "insecure test origin");
  for (const key of ["setAppBadge", "clearAppBadge", "share", "canShare", "getInstalledRelatedApps",
                     "managed", "lockedMode", "xr", "presentation", "install", "subApps", "windowControlsOverlay"]) {
    expect(!(key in navigator), "navigator." + key);
  }
  if ("document" in self) {
    for (const key of ["onbeforeinstallprompt", "onappinstalled", "BeforeInstallPromptEvent",
                       "SubApps", "LaunchQueue", "LaunchParams", "launchQueue", "WindowControlsOverlay",
                       "Presentation", "PresentationRequest", "PresentationConnection", "RemotePlayback",
                       "LockedMode", "NavigatorManagedData", "HTMLInstallElement", "maximize", "minimize", "restore", "setResizable"]) {
      expect(!(key in self), "window." + key);
    }
    for (const key of ["speechSynthesis", "SpeechSynthesis", "SpeechSynthesisUtterance",
                       "SpeechRecognition", "webkitSpeechRecognition", "SpeechGrammar",
                       "webkitSpeechGrammarList", "SpeechRecognitionEvent", "SpeechRecognitionPhrase"]) {
      expect(!(key in self), "window." + key);
    }
    expect(document.createElement("install") instanceof HTMLUnknownElement, "install tag");
    expect(!("PaymentRequest" in self || "PaymentResponse" in self ||
             "paymentManager" in ServiceWorkerRegistration.prototype), "payment requests");
    expect("showPicker" in HTMLInputElement.prototype, "file picker");
    expect("get" in navigator.credentials && "IdentityCredential" in self, "FedCM");
    expect(!CSS.supports("selector(:xr-overlay)"), "XR overlay selector");
    expect(CSS.supports("selector(:fullscreen)") && "requestFullscreen" in Element.prototype,
           "ordinary fullscreen");
    checkSharedGetters(expect);
    checkInert(expect);
    expect("documentPictureInPicture" in self, "document PiP");
    const video = document.createElement("video");
    expect(!("remote" in video || "disableRemotePlayback" in video), "remote video controls");
    expect(!video.controlsList.supports("noremoteplayback"), "remote controlsList");
    expect("requestPictureInPicture" in video && "disablePictureInPicture" in video, "video PiP");
    expect("requestMediaKeySystemAccess" in navigator && "setMediaKeys" in video, "EME");
    expect("mediaSession" in navigator, "media session");
    const contentType = 'video/webm; codecs="vp8"';
    const config = {type: "file", video: {contentType, width: 360, height: 240,
                                         bitrate: 500000, framerate: 30}};
    const prediction = async () => {
      const info = await navigator.mediaCapabilities.decodingInfo(config);
      expect(info.supported && typeof info.smooth === "boolean" &&
             typeof info.powerEfficient === "boolean", "VP8 MediaCapabilities");
    };
    await prediction();
    const access = await navigator.requestMediaKeySystemAccess("org.w3.clearkey",
        [{initDataTypes: ["webm"], videoCapabilities: [{contentType}]}]);
    const keys = await access.createMediaKeys();
    await video.setMediaKeys(keys);
    expect(video.mediaKeys === keys, "ClearKey attachment");
    video.controls = video.muted = true;
    document.body.append(video);
    const captions = video.addTextTrack("captions", "English", "en");
    captions.mode = "showing";
    const cue = new VTTCue(0.125, 0.375, "caption");
    captions.addCue(cue);
    video.preload = "metadata";
    const metadata = new Promise((resolve, reject) => {
      video.onloadedmetadata = resolve;
      video.onerror = () => reject(Error(video.error.message));
    });
    video.src = "/clip.wav";
    await metadata;
    expect(video.duration === 0.5 && video.paused, "metadata-only media load");
    await video.play();
    expect(!video.paused, "local media playback");
    video.pause();
    const seek = new Promise(resolve => { video.onseeked = resolve; });
    video.currentTime = 0.25;
    await seek;
    expect(Math.abs(video.currentTime - 0.25) < 0.002, "media seek got " + video.currentTime);
    expect(captions.activeCues?.[0]?.text === "caption", "WebVTT cue active after seek");
    const ended = new Promise(resolve => { video.onended = resolve; });
    await video.play();
    await ended;
    expect(video.ended && video.paused && video.currentTime >= 0.49, "playback ended");
    video.onerror = null;
    video.removeAttribute("src");
    video.load();

    const canvas = document.createElement("canvas");
    await video.setMediaKeys(null);
    expect(!video.mediaKeys, "ClearKey detachment");
    canvas.width = config.video.width;
    canvas.height = config.video.height;
    const ctx = canvas.getContext("2d");
    const stream = canvas.captureStream(30);
    video.srcObject = stream;
    const frame = new Promise(resolve => video.requestVideoFrameCallback(resolve));
    const playback = video.play();
    ctx.fillRect(0, 0, 10, 10);
    await Promise.all([frame, playback]);
    expect(video.videoWidth === canvas.width && video.videoHeight === canvas.height,
           "canvas stream video frame");
    video.srcObject = null;

    // Exercise recording from a live canvas and playing its output back.
    const recorder = new MediaRecorder(stream, {mimeType: contentType});
    const data = new Promise((resolve, reject) => {
      recorder.ondataavailable = event => resolve(event.data);
      recorder.onerror = event => reject(event.error);
    });
    recorder.start();
    let frameNumber = 0;
    await new Promise(resolve => {
      const start = performance.now();
      const timer = setInterval(() => {
        ctx.fillStyle = frameNumber++ % 2 ? "green" : "blue";
        ctx.fillRect(0, 0, canvas.width, canvas.height);
        if (performance.now() - start >= (decodeHistory ? 7500 : 850)) {
          clearInterval(timer);
          resolve();
        }
      }, 33);
    });
    recorder.stop();
    const recording = await data;
    const url = URL.createObjectURL(recording);
    stream.getTracks().forEach(track => track.stop());
    const decoded = new Promise((resolve, reject) => {
      video.onended = resolve;
      video.onerror = () => reject(Error(video.error.message));
    });
    video.src = url;
    await video.play();
    await decoded;
    const {totalVideoFrames, droppedVideoFrames} = video.getVideoPlaybackQuality();
    playbackQuality = {totalVideoFrames, droppedVideoFrames, seconds: video.currentTime,
                       visibility: document.visibilityState};
    expect(video.videoWidth === 360 && video.videoHeight === 240 && video.ended &&
           totalVideoFrames >= 2 && droppedVideoFrames < totalVideoFrames, "VP8 playback");
    video.removeAttribute("src");
    video.load();
    URL.revokeObjectURL(url);
    await prediction();
    if (decodeHistory) {
      playbackQuality.mse = await checkMediaSource(video, recording, contentType);
      // A busy machine can produce variable-rate canvas recordings. The
      // decode reporter needs five stable rate samples before it records.
      playbackQuality.fixedRate = await checkClip(video, "/clip.webm", 360, 240, 0);
      if (!MediaSource.isTypeSupported('video/mp4; codecs="avc1.42E01E,mp4a.40.2"') ||
          !video.canPlayType('audio/mp4; codecs="mp4a.40.2"')) throw Error("MSE AVC/AAC support");
      playbackQuality.h264 = await checkClip(video, "/clip.mp4", 720, 1280, .2);
    }
    expect("getUserMedia" in navigator.mediaDevices, "media devices");
    // Drive real Web Audio and WebRTC track plumbing without opening a device.
    const offline = new OfflineAudioContext(1, 4096, 48000);
    const tone = offline.createOscillator();
    tone.connect(offline.destination);
    tone.start();
    const rendered = await offline.startRendering();
    expect(rendered.getChannelData(0).some(v => v > 0.5), "Web Audio rendering");
    const context = new AudioContext();
    const dest = context.createMediaStreamDestination();
    const [track] = dest.stream.getAudioTracks();
    expect(track.readyState === "live", "audio capture track");
    track.contentHint = "speech";
    const peer = new RTCPeerConnection({iceServers: []});
    const sender = peer.addTrack(track, dest.stream);
    expect((await peer.createOffer()).sdp.includes("m=audio") && sender.track === track &&
           track.contentHint === "speech", "WebRTC audio");
    if (decodeHistory) {
      playbackQuality.rtc = await checkLoopback(video, peer, canvas, context, dest);
    }
    peer.close();
    video.remove();
    track.stop();
    await context.close();
  }
  for (const key of ["PushManager", "PushSubscription", "PushEvent", "PushMessageData"]) {
    expect(!(key in self), key);
  }
  expect(!("periodicSync" in ServiceWorkerRegistration.prototype ||
           "PeriodicSyncManager" in self || "PeriodicSyncEvent" in self), "periodic sync");
  expect(!("backgroundFetch" in ServiceWorkerRegistration.prototype), "registration.backgroundFetch");
  for (const key of ["BackgroundFetchManager", "BackgroundFetchRegistration", "BackgroundFetchRecord"]) {
    expect(!(key in self), key);
  }
  expect(!("index" in ServiceWorkerRegistration.prototype || "ContentIndex" in self), "content index");
  expect(!("pushManager" in ServiceWorkerRegistration.prototype), "registration.pushManager");
  if ("document" in self) {
    expect(typeof Notification.requestPermission === "function", "notifications");
    await navigator.serviceWorker.register("/sw.js");
    const reg = await navigator.serviceWorker.ready;
    const channel = new MessageChannel();
    const response = new Promise(resolve => { channel.port1.onmessage = e => resolve(e.data); });
    reg.active.postMessage(null, [channel.port2]);
    const sw = await response;
    if (sw.error) throw Error(sw.error);
    expect(!sw.payment, "service worker payment handler");
    expect(!sw.backgroundFetch, "service worker background fetch");
    expect(sw.sync && !sw.periodic, "service worker background sync");
    // Hold a real sync in flight, then register the same tag again. The new
    // event must wait for the first waitUntil and run exactly once.
    const nextSync = () => new Promise(resolve => {
      navigator.serviceWorker.addEventListener("message", resolve, {once: true});
    });
    const firstSync = nextSync();
    await reg.sync.register("blink-sync");
    const first = await firstSync;
    expect(first.data === "blink-sync", "trusted sync delivery");
    const secondSync = nextSync();
    await reg.sync.register("blink-sync");
    const tags = await reg.sync.getTags();
    expect(tags.length === 1 && tags[0] === "blink-sync", "in-flight tag deduplication");
    first.ports[0].postMessage("finish");
    const second = await secondSync;
    expect(second.data === "blink-sync", "sync registered during delivery");
    second.ports[0].postMessage("finish");
    const deadline = performance.now() + 5000;
    while ((await reg.sync.getTags()).length) {
      if (performance.now() > deadline) throw Error("completed sync tag retained");
      await new Promise(resolve => setTimeout(resolve, 20));
    }
    expect(!sw.index, "service worker content index");
    expect(!sw.push && !sw.badge, "service worker push or badge");
    expect(sw.notifications && sw.cache, "service worker notification or cache APIs");
    await reg.unregister();
    for (const name of ["push", "background-fetch", "payment-handler", "periodic-background-sync"]) {
      try {
        await navigator.permissions.query({name});
        errors.push(name + " permission descriptor");
      } catch (error) {
        expect(error instanceof TypeError, "wrong " + name + " permission exception");
      }
    }
  }
  expect(!("ml" in navigator) && !("MLContext" in self) && !("MLTensor" in self),
         "WebNN");
  expect(("gpu" in navigator) === dawn, "navigator.gpu");
  for (const key of ["GPU", "GPUDevice", "GPUCanvasContext", "GPUTexture", "GPUBufferUsage"]) {
    expect((key in self) === dawn, key);
  }
  let device;
  if (dawn) {
    const adapter = await navigator.gpu.requestAdapter({
      get xrCompatible() { errors.push("obsolete XR adapter option"); return false; },
    });
    expect(adapter, "Mac WebGPU adapter");
    if (adapter) {
      device = await adapter.requestDevice();
      const buffer = device.createBuffer({
        size: 4, usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ,
      });
      device.queue.writeBuffer(buffer, 0, new Uint32Array([42]));
      await buffer.mapAsync(GPUMapMode.READ);
      expect(new Uint32Array(buffer.getMappedRange())[0] === 42, "WebGPU readback");
      buffer.unmap();
      buffer.destroy();
    }
  }
  const factories = {offscreen: () => new OffscreenCanvas(4, 4)};
  if ("document" in self) factories.html = () => document.createElement("canvas");
  for (const [kind, canvas] of Object.entries(factories)) {
    const surface = canvas();
    const gpu = surface.getContext("webgpu");
    expect(dawn ? gpu instanceof GPUCanvasContext : gpu === null, kind + " WebGPU");
    if (gpu && device) {
      // Force the canvas mailbox and Dawn wire paths in both Window and Worker.
      gpu.configure({
        device, format: navigator.gpu.getPreferredCanvasFormat(),
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC,
      });
      const texture = gpu.getCurrentTexture();
      const buffer = device.createBuffer({
        size: 4, usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ,
      });
      const encoder = device.createCommandEncoder();
      encoder.beginRenderPass({colorAttachments: [{
        view: texture.createView(), clearValue: [0, 1, 0, 1],
        loadOp: "clear", storeOp: "store",
      }]}).end();
      encoder.copyTextureToBuffer({texture}, {buffer}, [1, 1]);
      device.queue.submit([encoder.finish()]);
      await buffer.mapAsync(GPUMapMode.READ);
      expect(new Uint8Array(buffer.getMappedRange()).join() === "0,255,0,255",
             kind + " WebGPU canvas readback");
      buffer.unmap();
      buffer.destroy();
      gpu.unconfigure();
    }
    const two = (gpu ? canvas() : surface).getContext("2d");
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
      expect(!("makeXRCompatible" in type.prototype), id + " makeXRCompatible");
      const ctx = canvas().getContext(id, {
        get xrCompatible() { errors.push("obsolete XR context option"); return false; },
      });
      if (!ctx) {
        expect(!requireGL, kind + " " + id + " driver unavailable");
        continue;
      }
      expect(!("xrCompatible" in ctx.getContextAttributes()), id + " xrCompatible");
      const pixels = new Uint8Array(4);
      ctx.clearColor(0, 1, 0, 1);
      ctx.clear(ctx.COLOR_BUFFER_BIT);
      ctx.readPixels(0, 0, 1, 1, ctx.RGBA, ctx.UNSIGNED_BYTE, pixels);
      expect(ctx instanceof type && pixels.join() === "0,255,0,255", kind + " " + id);
      gl.push(kind + " " + id);
    }
  }
  device?.destroy();
  return {errors, gl, playbackQuality};
}

// Drive the real decoder paths as well as checking feature detection.
async function seekThroughEnd(video, position) {
  const ended = new Promise((resolve, reject) => {
    video.onended = resolve;
    video.onerror = () => reject(Error(video.error.message));
  });
  video.currentTime = position;
  await video.play();
  await ended;
  const {totalVideoFrames, droppedVideoFrames} = video.getVideoPlaybackQuality();
  if (!video.ended || video.currentTime <= position || totalVideoFrames < 2 ||
      droppedVideoFrames >= totalVideoFrames) throw Error("no decoded frames after seek");
  URL.revokeObjectURL(video.src);
  video.removeAttribute("src");
  video.load();
  return {totalVideoFrames, droppedVideoFrames};
}

async function checkMediaSource(video, recording, type) {
  const source = new MediaSource();
  const opened = new Promise(resolve => { source.onsourceopen = resolve; });
  video.src = URL.createObjectURL(source);
  await opened;
  const buffer = source.addSourceBuffer(type);
  const appended = new Promise((resolve, reject) => {
    buffer.onupdateend = resolve;
    buffer.onerror = () => reject(Error("MSE WebM append failed"));
  });
  buffer.appendBuffer(await recording.arrayBuffer());
  await appended;
  source.endOfStream();
  return seekThroughEnd(video, buffer.buffered.end(buffer.buffered.length - 1) * .75);
}

async function checkClip(video, path, width, height, fraction) {
  const loaded = new Promise((resolve, reject) => {
    video.onloadedmetadata = resolve;
    video.onerror = () => reject(Error(video.error.message));
  });
  video.src = URL.createObjectURL(await (await fetch(path)).blob());
  await loaded;
  if (video.videoWidth !== width || video.videoHeight !== height) throw Error(path + " dimensions");
  return seekThroughEnd(video, video.duration * fraction);
}

async function checkLoopback(video, sender, canvas, context, dest) {
  const receiver = new RTCPeerConnection({iceServers: []});
  const stream = canvas.captureStream(24);
  const tone = context.createOscillator();
  tone.connect(dest);
  tone.start();
  const ctx = canvas.getContext("2d");
  let frame = 0;
  const timer = setInterval(() => {
    ctx.fillStyle = frame++ % 2 ? "red" : "green";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
  }, 40);
  try {
    sender.addTrack(stream.getVideoTracks()[0], stream);
    const remote = new MediaStream();
    receiver.ontrack = e => remote.addTrack(e.track);
    video.srcObject = remote;
    // Wait for both descriptions before forwarding queued local candidates.
    const candidates = [];
    for (const [from, to] of [[sender, receiver], [receiver, sender]]) {
      from.onicecandidate = ({candidate}) => {
        if (candidate) candidates.push(() => to.addIceCandidate(candidate));
      };
    }
    await sender.setLocalDescription(await sender.createOffer());
    await receiver.setRemoteDescription(sender.localDescription);
    await receiver.setLocalDescription(await receiver.createAnswer());
    await sender.setRemoteDescription(receiver.localDescription);
    const deadline = performance.now() + 10000;
    const inbound = {};
    let playbackError;
    video.play().catch(error => { playbackError = error; });
    while (performance.now() < deadline) {
      if (playbackError) throw playbackError;
      for (const add of candidates.splice(0)) await add();
      (await receiver.getStats()).forEach(report => {
        if (report.type === "inbound-rtp")
          inbound[report.kind] = report.framesDecoded ?? report.totalSamplesReceived;
      });
      if (inbound.audio > 0 && inbound.video >= 10 && video.currentTime > .3 &&
          video.videoWidth === canvas.width && video.videoHeight === canvas.height) {
        return inbound;
      }
      await new Promise(resolve => setTimeout(resolve, 50));
    }
    throw Error("WebRTC loopback stalled: " + JSON.stringify(inbound));
  } finally {
    clearInterval(timer);
    tone.stop();
    receiver.close();
    video.srcObject = null;
    stream.getTracks().forEach(track => track.stop());
  }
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
  onsync = event => event.waitUntil((async () => {
    const [client] = await self.clients.matchAll({includeUncontrolled: true});
    const channel = new MessageChannel();
    const finished = new Promise(resolve => { channel.port1.onmessage = resolve; });
    client.postMessage(event.isTrusted && event.tag, [channel.port2]);
    await finished;
  })());
  onmessage = event => event.waitUntil((async () => {
    const cache = await caches.open("blink-test");
    await cache.put("/item", new Response("stored"));
    event.ports[0].postMessage({
      payment: "paymentManager" in registration || "onpaymentrequest" in self ||
          "oncanmakepayment" in self || "onabortpayment" in self,
      backgroundFetch: "backgroundFetch" in registration || "BackgroundFetchEvent" in self ||
          ["abort", "click", "fail", "success"].some(type => ("onbackgroundfetch" + type) in self),
      sync: "sync" in registration && "onsync" in self,
      periodic: "periodicSync" in registration || "onperiodicsync" in self ||
          "PeriodicSyncEvent" in self || "PeriodicSyncManager" in self,
      index: "oncontentdelete" in self || "ContentIndexEvent" in self || "index" in registration,
      push: "onpush" in self || "onpushsubscriptionchange" in self || "PushEvent" in self ||
          "PushSubscriptionChangeEvent" in self || "pushManager" in registration,
      badge: "setAppBadge" in navigator || "clearAppBadge" in navigator,
      notifications: "showNotification" in registration && "onnotificationclick" in self,
      cache: (await (await cache.match("/item")).text()) === "stored" &&
          (await (await caches.match("/item")).text()) === "stored" &&
          (await cache.keys()).some(key => key.url === new URL("/item", location).href),
    });
  })().catch(error => event.ports[0].postMessage({error: String(error)})));
} else {
  onmessage = e => check(e.data).then(result => postMessage(result))
      .catch(error => postMessage({errors: [String(error), error.stack]}));
}
