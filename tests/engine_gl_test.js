// Page half of engine_gl_test.py. Every check reads pixels back, and most first
// read a baseline, so an operation that silently does nothing fails.
"use strict";

// Two seconds of 64x64 video: IMAGE for the first, SWAPPED for the second.
const CLIPS = {
  vp8: ["video/webm", "" +
    "GkXfo59ChoEBQveBAULygQRC84EIQoKEd2VibUKHgQJChYECGFOAZwEAAAAAAATyEU2bdLpNu4tTq4QVSalmU6yBoU27" +
    "i1OrhBZUrmtTrIHGTbuMU6uEElTDZ1OsggETTbuMU6uEHFO7a1OsggTJ7AEAAAAAAABZAAAAAAAAAAAAAAAAAAAAAAAA" +
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA" +
    "AAAVSalmoCrXsYMPQkBNgIRMYXZmV0GETGF2ZkSJiECfQAAAAAAAFlSua8iuAQAAAAAAAD/XgQFzxYgAAAAAAAAAAZyB" +
    "ACK1nIN1bmSIgQCGhVZfVlA4g4EBI+ODhAX14QDgkLCBQLqBQJqBAlWwhFW5gQESVMNn0HNzzWPAi2PFiAAAAAAAAAAB" +
    "Z8iYRaOHRU5DT0RFUkSHi0xhdmMgbGlidnB4Z8ihRaOIRFVSQVRJT05Eh5MwMDowMDowMi4wMDAwMDAwMDAAH0O2dUNb" +
    "54EAo0DAgQAAgFAIAJ0BKkAAQAAARwiFhYiFhIgCAgJ11rv5n+APKVV+4h+AP6if0DoxtBewP6n7hIP/bAwQH9q/f/u4" +
    "Dq/xT0dR1fNvvabVJqcWtgD+/W7KJCQqEYvul7OCV+UO94AsNNaCJISkrRABe6tBn6W/gAGqCM1V4AAAAAADAMAAAA81" +
    "3iCLu/ABjOeagN+r/tlF8EZoCxf3hyvo270QVxIAnGAAAAxQxQAP//Yq/c2udA5W97TzMK2uBa+phqaQo6eBAGQA8QEA" +
    "ARAkABgAG0Av9ABkbx0gAAAAAAAFwYAAAAADAYoAAACjloEAyADRAQABECQAGAAYWC/0AAiOgACjloEBLADRAQABECQA" +
    "GAAYWC/0AAiOgACjloEBkADRAQABECQAGAAYWC/0AAiOgACjloEB9ADRAQABECQAGAAYWC/0AAiOgACjloECWADRAQAB" +
    "ECQAGAAYWC/0AAiOgACjnoECvADRAQABEBAUYABnAL/QANtneAAAAAASoAAAAKOWgQMgANEBAAEQJAAYABhYL/QACI6A" +
    "AKOWgQOEANEBAAEQJAAYABhYL/QACI6AAKNAt4ED6IAwBwCdASpAAEAAAEcIhYWIhYSIAgICdbolFp4p+AP6V8YL2B/R" +
    "rJ/7gOGB/UD9q/f/u47q/xT0dRxUx0MlOMldYtbA/v9NEv/8V+5wLy1V/8+rE0/Dj/9Yt4sqIAfxc5FMUzWAB8BlbGtq" +
    "AAAAAAAJZlNgA8OoZgdQvAA0Ga0YuYAAAAAAAgXiCIn6tsw4FTQiiJ/ayPfk+1c6FtZdx7+fMPkND4lHd4AylJrgMOHD" +
    "K8YJQKOWgQRMANEBAAEQJAAYABhYL/QACI6AAKOWgQSwANEBAAEQJAAYABhYL/QACI6AAKOWgQUUANEBAAEQJAAYABhY" +
    "L/QACI6AAKOWgQV4ANEBAAEQJAAYABhYL/QACI6AAKOWgQXcANEBAAEQJAAYABhYL/QACI6AAKOWgQZAANEBAAEQJAAY" +
    "ABhYL/QACI6AAKOogQakAPEBAAEQEBRgAG0Av9ABkadGAAAAAAAAAEfSXwAAAAAAAAgQYKOWgQcIANEBAAEQJAAYABhY" +
    "L/QACI6AAKOWgQdsANEBAAEQJAAYABhYL/QACI6AABxTu2uku4+zgQC3iveBAfGCAWjwgQO7kbOCA+i3i/eBAfGCAWjw" +
    "ggG3"],
  h264: ["video/mp4", "" +
    "AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAANTbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAB9AA" +
    "AQAAAQAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAA" +
    "AAAAAAAAAAAAAgAAAqJ0cmFrAAAAXHRraGQAAAADAAAAAAAAAAAAAAABAAAAAAAAB9AAAAAAAAAAAAAAAAAAAAAAAAEA" +
    "AAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAEAAAABAAAAAAAAkZWR0cwAAABxlbHN0AAAAAAAAAAEAAAfQ" +
    "AAAAAAABAAAAAAIabWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAAAoAAAAUABVxAAAAAAALWhkbHIAAAAAAAAAAHZpZGUA" +
    "AAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAABxW1pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZWYA" +
    "AAAAAAAAAQAAAAx1cmwgAAAAAQAAAYVzdGJsAAAAuXN0c2QAAAAAAAAAAQAAAKlhdmMxAAAAAAAAAAEAAAAAAAAAAAAA" +
    "AAAAAAAAAEAAQABIAAAASAAAAAAAAAABDExhdmMgbGlieDI2NAAAAAAAAAAAAAAAAAAAAAAAAAAAGP//AAAAL2F2Y0MB" +
    "QsAK/+EAF2dCwArZBCbARAAAAwAEAAADAFA8SJkgAQAFaMuAzLIAAAAQcGFzcAAAAAEAAAABAAAAFGJ0cnQAAAAAAAAS" +
    "dAAAAAAAAAAYc3R0cwAAAAAAAAABAAAAFAAABAAAAAAYc3RzcwAAAAAAAAACAAAAAQAAAAsAAAAcc3RzYwAAAAAAAAAB" +
    "AAAAAQAAABQAAAABAAAAZHN0c3oAAAAAAAAAAAAAABQAAAMrAAAACgAAAAoAAAAKAAAACgAAAAoAAAAKAAAACgAAAAoA" +
    "AAAKAAAAvgAAAAoAAAAKAAAACgAAAAoAAAAKAAAACgAAAAoAAAAKAAAACgAAABRzdGNvAAAAAAAAAAEAAAODAAAAPXVk" +
    "dGEAAAA1bWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAbWRpcmFwcGwAAAAAAAAAAAAAAAAIaWxzdAAAAAhmcmVlAAAEpW1k" +
    "YXQAAAJvBgX//2vcRem95tlIt5Ys2CDZI+7veDI2NCAtIGNvcmUgMTY1IHIzMjIyIGIzNTYwNWEgLSBILjI2NC9NUEVH" +
    "LTQgQVZDIGNvZGVjIC0gQ29weWxlZnQgMjAwMy0yMDI1IC0gaHR0cDovL3d3dy52aWRlb2xhbi5vcmcveDI2NC5odG1s" +
    "IC0gb3B0aW9uczogY2FiYWM9MCByZWY9MyBkZWJsb2NrPTE6MDowIGFuYWx5c2U9MHgxOjB4MTExIG1lPWhleCBzdWJt" +
    "ZT03IHBzeT0xIHBzeV9yZD0xLjAwOjAuMDAgbWl4ZWRfcmVmPTEgbWVfcmFuZ2U9MTYgY2hyb21hX21lPTEgdHJlbGxp" +
    "cz0xIDh4OGRjdD0wIGNxbT0wIGRlYWR6b25lPTIxLDExIGZhc3RfcHNraXA9MSBjaHJvbWFfcXBfb2Zmc2V0PS0yIHRo" +
    "cmVhZHM9MiBsb29rYWhlYWRfdGhyZWFkcz0xIHNsaWNlZF90aHJlYWRzPTAgbnI9MCBkZWNpbWF0ZT0xIGludGVybGFj" +
    "ZWQ9MCBibHVyYXlfY29tcGF0PTAgY29uc3RyYWluZWRfaW50cmE9MCBiZnJhbWVzPTAgd2VpZ2h0cD0wIGtleWludD0x" +
    "MCBrZXlpbnRfbWluPTEgc2NlbmVjdXQ9NDAgaW50cmFfcmVmcmVzaD0wIHJjX2xvb2thaGVhZD0xMCByYz1jcmYgbWJ0" +
    "cmVlPTEgY3JmPTE0LjAgcWNvbXA9MC42MCBxcG1pbj0wIHFwbWF4PTY5IHFwc3RlcD00IGlwX3JhdGlvPTEuNDAgYXE9" +
    "MToxLjAwAIAAAAC0ZYiEDvEYoAAyixwABOhjgADYNJxkQKAAL70SAAJWqHAAH6+JmT5n8ixUZEASIQLrA4AiNlhwBEbL" +
    "wOBOaWHAnNLSxTPEBZCAssDgkLLDgkLLwOCY8sOCY8tLFTCgACS/EAQABUaQgQABRtQcARWyw4Aitl+HAmNLDgTGl+1i" +
    "o0UAAbHoUAATWgABM9AAESkJAAESoAARIQABOKDgCK2WHAEVsvw4ACHfLDgAId8v2tRNdPXgAAAABkGaOB3hGAAAAAZB" +
    "mlQHeEYAAAAGQZpgO8IwAAAABkGagDvCMAAAAAZBmqA7wjAAAAAGQZrAO8IwAAAABkGa4DvCMAAAAAZBmwA7wjAAAAAG" +
    "QZsgN8IwAAAAumWIggO///8EUUAAUOfHAAGwaOAAI0Mn4f/4IooAAzIeOAANg8cAARnpOKjogARUIAkWBwAIKVLDgAQU" +
    "qXgcAEI+WHABCPlpYp4gXQgXWBwlJLDhKSXgcCKqWHAiqlpYrFAAE4CIAEAAXe0IAgACz8g4AEEKlhwAIIVL8OACFfLD" +
    "gAhXy/axjGigACR7EAIAAtboQACAAMP6DgBCESw4AQhEvw4AEEMlhwAIIZL9rXXFPEEk4gTIgTPpcAAAAAZBmjgd4RgA" +
    "AAAGQZpUB3hGAAAABkGaYDvCMAAAAAZBmoA7wjAAAAAGQZqgO8IwAAAABkGawDvCMAAAAAZBmuA7wjAAAAAGQZsAO8Iw" +
    "AAAABkGbIDfCMA=="],
};

const RED = [255, 0, 0, 255], LIME = [0, 255, 0, 255], BLUE = [0, 0, 255, 255];
const WHITE = [255, 255, 255, 255], BLACK = [0, 0, 0, 255], NONE = [0, 0, 0, 0];
const BASE = [255, 0, 255, 255];
// Top left, top right, bottom left, bottom right. Uploaded without a flip, the
// first row lands at the bottom of a GL framebuffer, so quads() has this order.
const IMAGE = [RED, LIME, BLUE, WHITE], SWAPPED = [BLUE, WHITE, RED, LIME];
const SIZE = 8, SOURCE = 64;
const KINDS = ["webgl", "webgl2"];

let checks = 0;
function expect(ok, what) {
  ++checks;
  if (!ok) throw Error(what);
}
const close = (a, b, tolerance) =>
  a.length === b.length && a.every((v, i) => Math.abs(v - b[i]) <= tolerance);
function same(actual, wanted, what, tolerance = 2) {
  const a = [...actual].flat(), b = [...wanted].flat();
  expect(close(a, b, tolerance), `${what}: got ${a}, wanted ${b}`);
}
function errorIs(gl, wanted, what) {
  const got = gl.getError();
  expect(got === gl[wanted], `${what}: got error 0x${got.toString(16)}, wanted ${wanted}`);
}
const clean = (gl, what) => errorIs(gl, "NO_ERROR", what);

const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
function within(promise, what, ms = 15000) {
  return Promise.race([promise, sleep(ms).then(() => { throw Error("timed out: " + what); })]);
}
async function poll(probe, what, ms = 8000) {
  const deadline = performance.now() + ms;
  while (!probe()) {
    if (performance.now() > deadline) throw Error("timed out: " + what);
    await sleep(30);
  }
  ++checks;
}
// Resolves in a later task: whether a lost context may be restored is only
// settled once the event's dispatch is over, and microtasks run before that.
const event = (target, name, what = name, ms) => within(new Promise(resolve =>
  target.addEventListener(name, () => setTimeout(resolve), {once: true})), what, ms);

function surface(offscreen = false, size = SIZE) {
  if (offscreen) return new OffscreenCanvas(size, size);
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = size;
  return canvas;
}
function context(kind, canvas = surface()) {
  const gl = canvas.getContext(kind, {antialias: false, preserveDrawingBuffer: true});
  if (!gl) throw Error(kind + " context unavailable");
  return gl;
}
// Contexts past the per-page limit evict the oldest, so none may linger.
async function using(gl, body) {
  try {
    return await body(gl);
  } finally {
    if (!gl.isContextLost()) gl.getExtension("WEBGL_lose_context").loseContext();
  }
}

function pixel(gl, x, y) {
  const out = new Uint8Array(4);
  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, out);
  return [...out];
}
const quads = gl => [[2, 2], [6, 2], [2, 6], [6, 6]].map(([x, y]) => pixel(gl, x, y));
function baseline(gl) {
  gl.clearColor(1, 0, 1, 1);
  gl.clear(gl.COLOR_BUFFER_BIT);
  same(quads(gl), [BASE, BASE, BASE, BASE], "baseline");
}
// Paint colors the way they appear on the page, top row first.
function paintGL(gl, colors) {
  const w = gl.drawingBufferWidth / 2, h = gl.drawingBufferHeight / 2;
  gl.enable(gl.SCISSOR_TEST);
  colors.forEach((color, i) => {
    gl.scissor(i % 2 * w, i < 2 ? h : 0, w, h);
    gl.clearColor(...color.map(v => v / 255));
    gl.clear(gl.COLOR_BUFFER_BIT);
  });
  gl.disable(gl.SCISSOR_TEST);
}
function paint2D(ctx, colors) {
  const w = ctx.canvas.width / 2, h = ctx.canvas.height / 2;
  colors.forEach(([r, g, b], i) => {
    ctx.fillStyle = `rgb(${r} ${g} ${b})`;
    ctx.fillRect(i % 2 * w, i < 2 ? 0 : h, w, h);
  });
}
function quads2D(ctx) {
  const {width: w, height: h} = ctx.canvas;
  return [[1, 1], [3, 1], [1, 3], [3, 3]].map(
    ([x, y]) => [...ctx.getImageData(x * w / 4, y * h / 4, 1, 1).data]);
}

const VERTEX = `attribute vec2 p; uniform vec2 shift; uniform float z; varying vec2 uv;
  void main() { uv = p * .5 + .5 + shift; gl_Position = vec4(p, z, 1.); }`;
const VERTEX3 = `#version 300 es
  in vec2 p; uniform vec2 shift; out vec2 uv;
  void main() { uv = p * .5 + .5 + shift; gl_Position = vec4(p, 0., 1.); }`;
const FRAGMENT = `precision highp float; varying vec2 uv; uniform sampler2D tex;
  void main() { gl_FragColor = texture2D(tex, uv); }`;
const SOLID = `precision highp float; uniform vec4 color;
  void main() { gl_FragColor = color; }`;
const fragment3 = (uniforms, value) => `#version 300 es
  precision highp float; precision highp sampler3D;
  precision highp sampler2DArray; precision highp usampler2D;
  in vec2 uv; out vec4 color; ${uniforms}
  void main() { color = ${value}; }`;

class Kit {
  constructor(gl) {
    this.gl = gl;
    this.blit = this.program(VERTEX, FRAGMENT);
    this.quad = this.buffer(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]));
    gl.viewport(0, 0, SIZE, SIZE);
  }
  program(vertex, fragment, varyings) {
    const {gl} = this, program = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
      const shader = gl.createShader(type);
      gl.shaderSource(shader, source);
      gl.compileShader(shader);
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
        throw Error("shader: " + gl.getShaderInfoLog(shader));
      }
      gl.attachShader(program, shader);
    }
    gl.bindAttribLocation(program, 0, "p");
    if (varyings) gl.transformFeedbackVaryings(program, varyings, gl.SEPARATE_ATTRIBS);
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) {
      throw Error("link: " + gl.getProgramInfoLog(program));
    }
    return program;
  }
  buffer(target, data) {
    const {gl} = this, buffer = gl.createBuffer();
    gl.bindBuffer(target, buffer);
    gl.bufferData(target, data, gl.STATIC_DRAW);
    return buffer;
  }
  texture(target = this.gl.TEXTURE_2D) {
    const {gl} = this, texture = gl.createTexture();
    gl.bindTexture(target, texture);
    for (const name of ["TEXTURE_MIN_FILTER", "TEXTURE_MAG_FILTER"]) {
      gl.texParameteri(target, gl[name], gl.NEAREST);
    }
    for (const name of ["TEXTURE_WRAP_S", "TEXTURE_WRAP_T"]) {
      gl.texParameteri(target, gl[name], gl.CLAMP_TO_EDGE);
    }
    return texture;
  }
  image(data, width = 2, height = width, format = this.gl.RGBA, type = this.gl.UNSIGNED_BYTE) {
    const {gl} = this;
    gl.texImage2D(gl.TEXTURE_2D, 0, format, width, height, 0, format, type, data);
  }
  attach(texture, attachment = this.gl.COLOR_ATTACHMENT0) {
    const {gl} = this;
    gl.framebufferTexture2D(gl.FRAMEBUFFER, attachment, gl.TEXTURE_2D, texture, 0);
  }
  framebuffer(texture) {
    const {gl} = this, framebuffer = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    if (texture) this.attach(texture);
    return framebuffer;
  }
  use(program, values = {}) {
    const {gl} = this;
    gl.useProgram(program);
    for (const [name, value] of Object.entries(values)) {
      gl[`uniform${value.length}fv`](gl.getUniformLocation(program, name), value);
    }
  }
  draw(program = this.blit, values) {
    const {gl} = this;
    this.use(program, values);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.quad);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  }
  shows(wanted, what, program, values, tolerance) {
    const {gl} = this;
    clean(gl, what + " setup");
    baseline(gl);
    this.draw(program, values);
    clean(gl, what);
    same(quads(gl), wanted, what, tolerance);
  }
}

const bytes = (...colors) => new Uint8Array(colors.flat());

function textures(gl) {
  const kit = new Kit(gl);
  kit.texture();
  kit.image(bytes(...IMAGE));
  kit.shows(IMAGE, "RGBA upload");
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
  kit.image(bytes(...IMAGE));
  kit.shows(SWAPPED, "flipped upload");
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
  kit.image(bytes(...IMAGE));
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 1, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, bytes(BLACK));
  kit.shows([RED, BLACK, BLUE, WHITE], "sub upload");
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 1, 1, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, bytes(...IMAGE));
  errorIs(gl, "INVALID_VALUE", "sub upload past the edge");
  kit.shows([RED, BLACK, BLUE, WHITE], "texture after a rejected upload");

  const rgb = IMAGE.map(color => color.slice(0, 3));
  kit.image(bytes(rgb[0], rgb[1], [9, 9], rgb[2], rgb[3], [9, 9]), 2, 2, gl.RGB);
  kit.shows(IMAGE, "RGB rows padded to 4 bytes");
  gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
  kit.image(bytes(...rgb), 2, 2, gl.RGB);
  kit.shows(IMAGE, "tight RGB rows");
  gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
  kit.image(new Uint16Array([0xF800, 0x07E0, 0x001F, 0xFFFF]), 2, 2, gl.RGB,
            gl.UNSIGNED_SHORT_5_6_5);
  kit.shows(IMAGE, "565 upload");
  kit.image(bytes([128, 255]), 1, 1, gl.LUMINANCE_ALPHA);
  kit.shows(Array(4).fill([128, 128, 128, 255]), "luminance alpha");

  // Storage without data must read as zero, never as old memory.
  kit.image(null);
  kit.shows([NONE, NONE, NONE, NONE], "texture without data");
  kit.image(null);
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, bytes(RED));
  kit.shows([RED, NONE, NONE, NONE], "texture with one texel");

  kit.image(bytes(BLACK, WHITE, WHITE, BLACK));
  gl.viewport(0, 0, 1, 1);
  kit.draw();
  const texel = pixel(gl, 0, 0);
  expect(close(texel, BLACK, 2) || close(texel, WHITE, 2), "unfiltered texel: " + texel);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST_MIPMAP_NEAREST);
  kit.draw();
  same(pixel(gl, 0, 0), BLACK, "texture without its mipmaps");
  gl.generateMipmap(gl.TEXTURE_2D);
  kit.draw();
  same(pixel(gl, 0, 0), [128, 128, 128, 255], "generated mipmap", 3);
  gl.viewport(0, 0, SIZE, SIZE);

  const cube = gl.TEXTURE_CUBE_MAP;
  kit.texture(cube);
  const faces = [...IMAGE, BLACK, [9, 99, 199, 255]];
  faces.forEach((color, i) => gl.texImage2D(
    gl.TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE,
    bytes(color)));
  const cubeProgram = kit.program(VERTEX, `precision highp float;
    uniform samplerCube tex; uniform vec3 way;
    void main() { gl_FragColor = textureCube(tex, way); }`);
  faces.forEach((color, i) => {
    const way = [0, 0, 0];
    way[i >> 1] = i % 2 ? -1 : 1;
    kit.shows(Array(4).fill(color), "cube face " + i, cubeProgram, {way});
  });
  gl.bindTexture(cube, null);

  kit.texture();
  paintGL(gl, SWAPPED);  // IMAGE in GL order.
  gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 0, 0, SIZE, SIZE, 0);
  kit.shows(IMAGE, "copied framebuffer");
  gl.clearColor(0, 0, 0, 1);
  gl.clear(gl.COLOR_BUFFER_BIT);
  gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 4, 0, 0, 0, 4, 4);
  kit.shows([RED, BLACK, BLUE, WHITE], "copied part of the framebuffer");
}

function framebuffers(gl) {
  const kit = new Kit(gl);
  const solid = kit.program(VERTEX, SOLID);
  const target = kit.texture();
  kit.image(null, SIZE);
  kit.framebuffer(target);
  const depth = gl.createRenderbuffer();
  gl.bindRenderbuffer(gl.RENDERBUFFER, depth);
  gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_STENCIL, SIZE, SIZE);
  gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.RENDERBUFFER, depth);
  expect(gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE, "complete");

  baseline(gl);
  kit.draw();
  errorIs(gl, "INVALID_OPERATION", "sampling the texture being drawn to");
  same(quads(gl), Array(4).fill(BASE), "target after a rejected draw");
  gl.bindTexture(gl.TEXTURE_2D, null);

  const near = {color: [1, 0, 0, 1], z: [-.5]}, far = {color: [0, 1, 0, 1], z: [.5]};
  for (const test of [true, false]) {
    gl[test ? "enable" : "disable"](gl.DEPTH_TEST);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    kit.draw(solid, near);
    kit.draw(solid, far);
    same(pixel(gl, 4, 4), test ? RED : LIME, "depth test " + test);
  }
  gl.enable(gl.STENCIL_TEST);
  gl.clear(gl.STENCIL_BUFFER_BIT);
  gl.enable(gl.SCISSOR_TEST);
  gl.scissor(0, 0, 4, SIZE);
  gl.stencilFunc(gl.ALWAYS, 1, 255);
  gl.stencilOp(gl.KEEP, gl.KEEP, gl.REPLACE);
  kit.draw(solid, near);
  gl.disable(gl.SCISSOR_TEST);
  gl.stencilFunc(gl.EQUAL, 1, 255);
  kit.draw(solid, {color: [0, 0, 1, 1]});
  gl.disable(gl.STENCIL_TEST);
  clean(gl, "depth and stencil");
  same(quads(gl), [BLUE, LIME, BLUE, LIME], "stencil");

  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  gl.bindTexture(gl.TEXTURE_2D, target);
  kit.shows([BLUE, LIME, BLUE, LIME], "sampling a finished target");

  kit.framebuffer();
  expect(gl.checkFramebufferStatus(gl.FRAMEBUFFER) ===
         gl.FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT, "empty framebuffer status");
  gl.clear(gl.COLOR_BUFFER_BIT);
  errorIs(gl, "INVALID_FRAMEBUFFER_OPERATION", "clearing an empty framebuffer");
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);

  // Deleting a bound buffer detaches it from the attribute using it.
  gl.deleteBuffer(kit.quad);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  errorIs(gl, "INVALID_OPERATION", "drawing from a deleted buffer");
}

async function sources(gl) {
  const kit = new Kit(gl);
  const flips = async (source, what) => {
    kit.texture();
    for (const flip of [false, true]) {
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, flip);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, source);
      // ImageBitmap orientation is fixed when the bitmap is made.
      const flipped = flip && !(source instanceof ImageBitmap);
      kit.shows(flipped ? SWAPPED : IMAGE, `${what}, flip ${flip}`);
    }
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
  };
  for (const willReadFrequently of [false, true]) {
    const ctx = surface(false, SOURCE).getContext("2d", {willReadFrequently});
    paint2D(ctx, IMAGE);
    const name = `2D canvas, readback ${willReadFrequently}`;
    await flips(ctx.canvas, name);
    await flips(await createImageBitmap(ctx.canvas), "ImageBitmap of " + name);
    await flips(ctx.getImageData(0, 0, SOURCE, SOURCE), "ImageData of " + name);

    ctx.clearRect(0, 0, SOURCE, SOURCE);
    ctx.fillStyle = "rgb(255 0 0 / 50%)";
    ctx.fillRect(0, 0, SOURCE, SOURCE);
    for (const premultiply of [false, true]) {
      gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, premultiply);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, ctx.canvas);
      kit.shows(Array(4).fill([premultiply ? 128 : 255, 0, 0, 128]),
                `${name}, premultiply ${premultiply}`, undefined, undefined, 3);
    }
    gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
  }
  for (const kind of KINDS) {
    await using(context(kind, surface(false, SOURCE)), async other => {
      paintGL(other, IMAGE);
      await flips(other.canvas, kind + " canvas");
      const ctx = surface(false, SOURCE).getContext("2d");
      ctx.drawImage(other.canvas, 0, 0);
      same(quads2D(ctx), IMAGE, kind + " canvas drawn in 2D");
    });
  }
}

async function webgl2Only(gl) {
  const kit = new Kit(gl);
  kit.texture();
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 2, 2);
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, bytes(...IMAGE));
  kit.shows(IMAGE, "immutable texture");
  kit.image(bytes(BLACK), 1);
  errorIs(gl, "INVALID_OPERATION", "redefining an immutable texture");
  kit.shows(IMAGE, "immutable texture after a rejected upload");

  for (const [target, sampler, layers] of [
    ["TEXTURE_3D", "sampler3D", [.25, .75]], ["TEXTURE_2D_ARRAY", "sampler2DArray", [0, 1]],
  ]) {
    kit.texture(gl[target]);
    gl.texImage3D(gl[target], 0, gl.RGBA8, 2, 2, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE,
                  bytes(...IMAGE, ...SWAPPED));
    const program = kit.program(VERTEX3, fragment3(
      `uniform ${sampler} tex; uniform float layer;`, "texture(tex, vec3(uv, layer))"));
    kit.shows(IMAGE, target + " first layer", program, {layer: [layers[0]]});
    kit.shows(SWAPPED, target + " second layer", program, {layer: [layers[1]]});
    gl.bindTexture(gl[target], null);
  }

  kit.texture();
  gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.R8UI, 2, 2, 0, gl.RED_INTEGER, gl.UNSIGNED_BYTE,
                new Uint8Array([10, 60, 110, 250]));
  gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
  kit.shows([10, 60, 110, 250].map(v => [v, 0, 0, 255]), "integer texture",
            kit.program(VERTEX3, fragment3("uniform usampler2D tex;",
              "vec4(float(texture(tex, uv).r) / 255., 0., 0., 1.)")));
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 1, 1, 0, gl.RGBA, gl.FLOAT,
                new Float32Array([1000, -3, .25, 1]));
  kit.shows(Array(4).fill([255, 255, 64, 255]), "float texture",
            kit.program(VERTEX3, fragment3("uniform sampler2D tex;",
              `vec4(texture(tex, uv).r == 1000., texture(tex, uv).g == -3.,
                    texture(tex, uv).ba)`)));
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.SRGB8_ALPHA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE,
                bytes([188, 188, 188, 255]));
  kit.shows(Array(4).fill([128, 128, 128, 255]), "sRGB texture");

  const unpack = kit.buffer(gl.PIXEL_UNPACK_BUFFER, bytes(BASE, ...IMAGE));
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 2, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE, 4);
  gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, null);
  gl.deleteBuffer(unpack);
  kit.shows(IMAGE, "upload from a pixel buffer");
  const pack = kit.buffer(gl.PIXEL_PACK_BUFFER, new Uint8Array(SIZE * SIZE * 4));
  gl.readPixels(0, 0, SIZE, SIZE, gl.RGBA, gl.UNSIGNED_BYTE, 0);
  const packed = new Uint8Array(SIZE * SIZE * 4);
  gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 0, packed);
  gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);
  gl.deleteBuffer(pack);
  same([packed.slice(0, 4), packed.slice(-4)].map(v => [...v]), [RED, WHITE],
       "readback through a pixel buffer");

  // One width to the right: clamping keeps the last texel, repeating wraps.
  const shift = {shift: [1, 0]};
  kit.shows([LIME, LIME, WHITE, WHITE], "texture's own wrap", undefined, shift);
  const sampler = gl.createSampler();
  gl.samplerParameteri(sampler, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.samplerParameteri(sampler, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  gl.bindSampler(0, sampler);
  kit.shows(IMAGE, "sampler object's wrap", undefined, shift);
  gl.deleteSampler(sampler);
  kit.shows([LIME, LIME, WHITE, WHITE], "wrap after deleting the sampler", undefined, shift);
  kit.use(kit.blit, {shift: [0, 0]});

  const attachments = [gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1];
  const outputs = attachments.map(() => {
    const texture = kit.texture();
    kit.image(null, SIZE);
    return texture;
  });
  const multi = kit.framebuffer();
  outputs.forEach((texture, i) => kit.attach(texture, attachments[i]));
  gl.bindTexture(gl.TEXTURE_2D, null);
  gl.drawBuffers(attachments);
  kit.draw(kit.program(VERTEX3, `#version 300 es
    precision highp float;
    layout(location=0) out vec4 a; layout(location=1) out vec4 b;
    void main() { a = vec4(1, 0, 0, 1); b = vec4(0, 0, 1, 1); }`));
  clean(gl, "two color attachments");
  [RED, BLUE].forEach((color, i) => {
    gl.readBuffer(attachments[i]);
    same(pixel(gl, 4, 4), color, "color attachment " + i);
  });

  const samples = gl.createFramebuffer(), store = gl.createRenderbuffer();
  gl.bindRenderbuffer(gl.RENDERBUFFER, store);
  gl.renderbufferStorageMultisample(
    gl.RENDERBUFFER, Math.min(4, gl.getParameter(gl.MAX_SAMPLES)), gl.RGBA8, SIZE, SIZE);
  gl.bindFramebuffer(gl.FRAMEBUFFER, samples);
  gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, store);
  gl.clearColor(0, 1, 0, 1);
  gl.clear(gl.COLOR_BUFFER_BIT);
  gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, multi);
  gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.NONE]);
  gl.blitFramebuffer(0, 0, SIZE, SIZE, 0, 0, SIZE, SIZE, gl.COLOR_BUFFER_BIT, gl.NEAREST);
  gl.bindFramebuffer(gl.FRAMEBUFFER, multi);
  clean(gl, "multisample resolve");
  [LIME, BLUE].forEach((color, i) => {
    gl.readBuffer(attachments[i]);
    same(pixel(gl, 4, 4), color, "attachment after resolve " + i);
  });
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);

  const solid = kit.program(VERTEX, SOLID);
  const full = gl.createVertexArray(), left = gl.createVertexArray();
  for (const [array, right] of [[full, 1], [left, 0]]) {
    gl.bindVertexArray(array);
    kit.buffer(gl.ARRAY_BUFFER, new Float32Array([-1, -1, right, -1, -1, 1, right, 1]));
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  }
  for (const [array, color, wanted] of [
    [full, [1, 0, 0, 1], [RED, RED, RED, RED]], [left, [0, 0, 1, 1], [BLUE, RED, BLUE, RED]],
    [full, [0, 1, 0, 1], [LIME, LIME, LIME, LIME]],
  ]) {
    gl.bindVertexArray(array);
    kit.use(solid, {color});
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    same(quads(gl), wanted, "vertex array");
  }
  gl.bindVertexArray(null);
  clean(gl, "vertex arrays");

  const feedback = kit.program(`#version 300 es
    layout(std140) uniform Block { vec4 change; };
    in vec2 p; out vec2 captured;
    void main() { captured = p * change.xy + change.zw; gl_Position = vec4(0, 0, 0, 1);
                  gl_PointSize = 1.; }`,
    fragment3("", "vec4(1)").replace("in vec2 uv;", ""), ["captured"]);
  gl.uniformBlockBinding(feedback, gl.getUniformBlockIndex(feedback, "Block"), 1);
  const block = kit.buffer(gl.UNIFORM_BUFFER, new Float32Array([2, 3, 10, 20]));
  gl.bindBufferBase(gl.UNIFORM_BUFFER, 1, block);
  const captured = kit.buffer(gl.TRANSFORM_FEEDBACK_BUFFER, new Float32Array(8));
  const capture = gl.createTransformFeedback();
  gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, capture);
  gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, captured);
  gl.bindBuffer(gl.ARRAY_BUFFER, kit.quad);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  gl.useProgram(feedback);
  gl.enable(gl.RASTERIZER_DISCARD);
  clean(gl, "transform feedback setup");
  gl.beginTransformFeedback(gl.POINTS);
  gl.drawArrays(gl.TRIANGLES, 0, 3);
  errorIs(gl, "INVALID_OPERATION", "capturing triangles as points");
  gl.drawArrays(gl.POINTS, 0, 4);
  gl.endTransformFeedback();
  gl.disable(gl.RASTERIZER_DISCARD);
  gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, null);
  gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, null);
  gl.bindBuffer(gl.TRANSFORM_FEEDBACK_BUFFER, null);
  gl.bindBuffer(gl.COPY_READ_BUFFER, captured);
  const values = new Float32Array(8);
  gl.getBufferSubData(gl.COPY_READ_BUFFER, 0, values);
  clean(gl, "transform feedback");
  same(values, [8, 17, 12, 17, 8, 23, 12, 23], "captured vertices", .001);

  for (const count of [0, 4]) {
    const query = gl.createQuery();
    kit.use(solid, {color: [1, 0, 0, 1]});
    gl.beginQuery(gl.ANY_SAMPLES_PASSED, query);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, count);
    gl.endQuery(gl.ANY_SAMPLES_PASSED);
    gl.flush();
    await poll(() => gl.getQueryParameter(query, gl.QUERY_RESULT_AVAILABLE), "query result");
    expect(!!gl.getQueryParameter(query, gl.QUERY_RESULT) === count > 0,
           `occlusion query of ${count} vertices`);
  }
}

function multiDraw(gl) {
  const kit = new Kit(gl);
  const ext = gl.getExtension("WEBGL_multi_draw");
  expect(ext, "WEBGL_multi_draw missing");
  const two = gl instanceof WebGL2RenderingContext;
  const [input, output] = two ? ["in", "out"] : ["attribute", "varying"];
  const program = kit.program(`${two ? "#version 300 es" : ""}
    #extension GL_ANGLE_multi_draw : require
    ${input} vec2 p; ${input} vec2 offset; ${output} vec4 shade;
    void main() {
      shade = gl_DrawID == 0 ? vec4(1, 0, 0, 1) : gl_DrawID == 1 ? vec4(0, 1, 0, 1) :
              gl_DrawID == 2 ? vec4(0, 0, 1, 1) : vec4(1);
      gl_Position = vec4(p + offset, 0, 1);
    }`.trimStart(), two ? `#version 300 es
    precision highp float; in vec4 shade; out vec4 color;
    void main() { color = shade; }` : `precision highp float; varying vec4 shade;
    void main() { gl_FragColor = shade; }`);
  // Six vertices for each quarter of the framebuffer, in quads() order.
  const vertices = [[-1, -1], [0, -1], [-1, 0], [0, 0]].flatMap(([x, y]) =>
    [x, y, x + 1, y, x, y + 1, x, y + 1, x + 1, y, x + 1, y + 1]);
  const offset = gl.getAttribLocation(program, "offset");
  const offsets = kit.buffer(gl.ARRAY_BUFFER, new Float32Array([0, 0, 0, 1]));
  gl.vertexAttribPointer(offset, 2, gl.FLOAT, false, 0, 0);
  kit.buffer(gl.ARRAY_BUFFER, new Float32Array(vertices));
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  kit.buffer(gl.ELEMENT_ARRAY_BUFFER, Uint16Array.from({length: 24}, (_, i) => i));
  gl.useProgram(program);

  const list = (...values) => new Int32Array(values);
  const first = list(0, 6, 12, 18), start = list(0, 12, 24, 36);
  const all = list(6, 6, 6, 6), gap = list(6, 6, 0, 6), once = list(1, 1, 0, 1);
  const T = gl.TRIANGLES, U = gl.UNSIGNED_SHORT;
  const check = (what, draw, wanted, error = "NO_ERROR") => {
    baseline(gl);
    draw();
    errorIs(gl, error, what);
    same(quads(gl), wanted, what);
  };
  const untouched = [BASE, BASE, BASE, BASE];
  check("one plain draw", () => gl.drawArrays(T, 18, 6), [BASE, BASE, BASE, RED]);
  const gapped = [RED, LIME, BASE, WHITE];
  check("arrays", () => ext.multiDrawArraysWEBGL(T, first, 0, gap, 0, 4), gapped);
  check("elements", () => ext.multiDrawElementsWEBGL(T, gap, 0, U, start, 0, 4), gapped);
  check("arrays instanced once",
        () => ext.multiDrawArraysInstancedWEBGL(T, first, 0, all, 0, once, 0, 4), gapped);
  check("elements instanced once",
        () => ext.multiDrawElementsInstancedWEBGL(T, all, 0, U, start, 0, once, 0, 4), gapped);
  const middle = [BASE, RED, LIME, BASE];
  check("arrays from an offset",
        () => ext.multiDrawArraysWEBGL(T, first, 1, all, 1, 2), middle);
  check("elements from an offset",
        () => ext.multiDrawElementsWEBGL(T, all, 1, U, start, 1, 2), middle);

  gl.enableVertexAttribArray(offset);
  if (two) gl.vertexAttribDivisor(offset, 1);
  else gl.getExtension("ANGLE_instanced_arrays").vertexAttribDivisorANGLE(offset, 1);
  const twice = list(2, 1), stacked = [RED, LIME, RED, BASE];
  check("arrays instanced twice",
        () => ext.multiDrawArraysInstancedWEBGL(T, first, 0, all, 0, twice, 0, 2), stacked);
  check("elements instanced twice",
        () => ext.multiDrawElementsInstancedWEBGL(T, all, 0, U, start, 0, twice, 0, 2), stacked);
  gl.disableVertexAttribArray(offset);
  gl.deleteBuffer(offsets);

  check("no draws", () => ext.multiDrawArraysWEBGL(T, first, 0, all, 0, 0), untouched);
  check("more draws than list entries",
        () => ext.multiDrawArraysWEBGL(T, first, 0, all, 0, 5), untouched, "INVALID_OPERATION");
  check("offset past the list",
        () => ext.multiDrawElementsWEBGL(T, all, 3, U, start, 0, 2), untouched,
        "INVALID_OPERATION");
  check("negative draw count",
        () => ext.multiDrawArraysWEBGL(T, first, 0, all, 0, -1), untouched, "INVALID_VALUE");
}

async function suite(gl) {
  textures(gl);
  framebuffers(gl);
}

async function contextLoss(kind, offscreen) {
  const other = context(kind, surface(offscreen));
  const gl = context(kind, surface(offscreen));
  await using(other, () => using(gl, async () => {
    const kit = new Kit(other);
    kit.texture();
    kit.image(bytes(...IMAGE));
    kit.shows(IMAGE, "bystander before the loss");
    const old = new Kit(gl).texture();
    expect(gl.isTexture(old), "live texture");
    const ext = gl.getExtension("WEBGL_lose_context");
    ext.restoreContext();
    errorIs(gl, "INVALID_OPERATION", "restoring a live context");

    gl.canvas.addEventListener("webglcontextlost", e => e.preventDefault(), {once: true});
    let lost = event(gl.canvas, "webglcontextlost");
    ext.loseContext();
    expect(gl.isContextLost(), "context should be lost at once");
    expect(gl.getError() === gl.CONTEXT_LOST_WEBGL, "CONTEXT_LOST_WEBGL");
    clean(gl, "second error after the loss");
    ext.restoreContext();
    errorIs(gl, "INVALID_OPERATION", "restoring before the event");
    await lost;
    const untouched = new Uint8Array(4).fill(7);
    gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, untouched);
    same(untouched, [7, 7, 7, 7], "readback from a lost context", 0);
    kit.shows(IMAGE, "bystander during the loss");

    const restored = event(gl.canvas, "webglcontextrestored");
    ext.restoreContext();
    await restored;
    expect(!gl.isContextLost(), "context should be back");
    clean(gl, "restored context");
    expect(!gl.isTexture(old), "texture from before the loss");
    gl.bindTexture(gl.TEXTURE_2D, old);
    errorIs(gl, "INVALID_OPERATION", "binding a texture from before the loss");
    await suite(gl);
    multiDraw(gl);
    kit.shows(IMAGE, "bystander after the restore");

    // Without preventDefault the page has declined to restore.
    lost = event(gl.canvas, "webglcontextlost");
    gl.getExtension("WEBGL_lose_context").loseContext();
    await lost;
    gl.getError();
    ext.restoreContext();
    errorIs(gl, "INVALID_OPERATION", "restoring a declined context");
    await sleep(100);
    expect(gl.isContextLost(), "declined context should stay lost");
  }));
}

function scene(ctx, nudge = 0) {
  ctx.fillStyle = "white";
  ctx.fillRect(0, 0, 256, 256);
  const gradient = ctx.createLinearGradient(0, 0, 256, 0);
  gradient.addColorStop(0, "red");
  gradient.addColorStop(1, "blue");
  ctx.fillStyle = gradient;
  ctx.fillRect(0, 0, 256, 32);
  ctx.save();
  ctx.beginPath();
  ctx.arc(64 + nudge, 96, 40, 0, 7);
  ctx.clip();
  ctx.fillStyle = "lime";
  ctx.fillRect(0, 32, 256, 128);
  ctx.restore();
  ctx.fillStyle = "#123456";
  ctx.beginPath();
  ctx.moveTo(130 + nudge, 50);
  ctx.bezierCurveTo(260, 40, 260, 150, 190, 145);
  ctx.quadraticCurveTo(120, 140, 130 + nudge, 50);
  ctx.rect(170, 80, 30, 30);
  ctx.fill("evenodd");
  ctx.lineWidth = 9;
  ctx.lineJoin = "round";
  ctx.strokeStyle = "orange";
  ctx.setLineDash([25, 12]);
  ctx.stroke();
  ctx.setLineDash([]);
  ctx.save();
  ctx.shadowColor = "black";
  ctx.shadowBlur = 8;
  ctx.shadowOffsetX = 6;
  ctx.translate(50 + nudge, 200);
  ctx.rotate(.4);
  ctx.fillStyle = "gold";
  ctx.fillRect(-25, -25, 50, 50);
  ctx.restore();
  ctx.save();
  ctx.filter = "blur(4px)";
  ctx.fillStyle = "purple";
  ctx.fillRect(110 + nudge, 175, 40, 40);
  ctx.restore();
  ctx.globalCompositeOperation = "multiply";
  ctx.fillStyle = "yellow";
  ctx.fillRect(170 + nudge, 170, 40, 40);
  ctx.globalCompositeOperation = "source-over";
  ctx.fillStyle = "black";
  ctx.font = "24px sans-serif";
  ctx.fillText("Canvas text", 100 + nudge, 245);
}
function difference(a, b) {
  let far = 0;
  for (let i = 0; i < a.length; i += 4) {
    if ([0, 1, 2, 3].some(c => Math.abs(a[i + c] - b[i + c]) > 64)) ++far;
  }
  return far / (a.length / 4);
}
async function canvas2D() {
  for (const offscreen of [false, true]) {
    const render = (willReadFrequently, nudge) => {
      const ctx = surface(offscreen, 256).getContext("2d", {willReadFrequently});
      scene(ctx, nudge);
      const {data} = ctx.getImageData(0, 0, 256, 256);
      return {ctx, data, at: (x, y) => [...data.slice((y * 256 + x) * 4, (y * 256 + x) * 4 + 4)]};
    };
    // The readback canvas always rasters in software, so it's the control.
    const normal = render(false), software = render(true), moved = render(true, 12);
    for (const {at} of [normal, software]) {
      for (const [x, y, color] of [
        [128, 16, [128, 0, 128, 255]], [64, 96, LIME], [8, 96, WHITE], [185, 95, WHITE],
        [220, 95, [0x12, 0x34, 0x56, 255]], [50, 200, [255, 215, 0, 255]],
        [130, 195, [128, 0, 128, 255]], [190, 190, [255, 255, 0, 255]],
      ]) same(at(x, y), color, `2D point ${x},${y}`, 4);
    }
    const apart = difference(normal.data, software.data);
    expect(apart < .01, `2D canvas differs from software on ${apart} of its pixels`);
    expect(difference(moved.data, software.data) > .03, "a moved scene should differ");

    const {canvas} = normal.ctx;
    const blob = offscreen ? await canvas.convertToBlob() :
      await new Promise(resolve => canvas.toBlob(resolve));
    const back = surface(offscreen, 256).getContext("2d", {willReadFrequently: true});
    back.drawImage(await createImageBitmap(blob), 0, 0);
    same([difference(back.getImageData(0, 0, 256, 256).data, normal.data)], [0], "PNG copy", 0);
    const {data} = normal.ctx.getImageData(0, 0, 1, 1);
    normal.ctx.putImageData(new ImageData(new Uint8ClampedArray([1, 2, 3, 255]), 1), 9, 9);
    same(normal.ctx.getImageData(9, 9, 1, 1).data, [1, 2, 3, 255], "putImageData", 0);
    same(normal.ctx.getImageData(0, 0, 1, 1).data, data, "pixel beside putImageData", 0);
  }
}

async function loadClip(video, name) {
  const [type, data] = CLIPS[name];
  const raw = Uint8Array.from(atob(data), c => c.charCodeAt(0));
  const loaded = Promise.race([event(video, "loadeddata", name + " data"),
    new Promise((_, reject) => { video.onerror = () => reject(Error(video.error.message)); })]);
  video.muted = true;
  video.src = URL.createObjectURL(new Blob([raw], {type}));
  await loaded;
}
async function seek(video, time) {
  const seeked = event(video, "seeked");
  video.currentTime = time;
  await seeked;
}
// Decoding and the seeked event may race by a frame, so the sinks poll.
async function video2D(video, colors, what) {
  for (const willReadFrequently of [false, true]) {
    const ctx = surface(false, SOURCE).getContext("2d", {willReadFrequently});
    same(quads2D(ctx), Array(4).fill(NONE), "blank canvas");
    let got;
    await poll(() => {
      ctx.drawImage(video, 0, 0);
      return close((got = quads2D(ctx)).flat(), colors.flat(), 12);
    }, `${what} in 2D`).catch(e => { throw Error(`${e.message}, got ${got}`); });
  }
  const bitmap = await createImageBitmap(video);
  const ctx = surface(false, SOURCE).getContext("2d");
  ctx.drawImage(bitmap, 0, 0);
  same(quads2D(ctx), colors, what + " as ImageBitmap", 12);
}
async function videoGL(video, colors, what, gl) {
  const kit = new Kit(gl);
  const flipped = [colors[2], colors[3], colors[0], colors[1]];
  const upload = () =>
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, video);
  kit.texture();
  let got;
  await poll(() => {
    upload();
    baseline(gl);
    kit.draw();
    return close((got = quads(gl)).flat(), colors.flat(), 12);
  }, `${what} as a texture`).catch(e => { throw Error(`${e.message}, got ${got}`); });
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
  upload();
  kit.shows(flipped, what + " flipped", undefined, undefined, 12);
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
  kit.texture();
  kit.image(null, SOURCE);
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, gl.RGBA, gl.UNSIGNED_BYTE, video);
  kit.shows(colors, what + " as a sub upload", undefined, undefined, 12);
}
async function videos(webgl) {
  for (const name of Object.keys(CLIPS)) {
    const video = document.createElement("video");
    try {
      await loadClip(video, name);
      for (const [time, colors] of [[.5, IMAGE], [1.5, SWAPPED]]) {
        await seek(video, time);
        await video2D(video, colors, `${name} at ${time}`);
        for (const kind of webgl ? KINDS : []) {
          await using(context(kind), gl => videoGL(video, colors, `${name} at ${time}`, gl));
        }
      }
      await seek(video, 0);
      const ended = event(video, "ended", name + " playback");
      const before = video.getVideoPlaybackQuality().totalVideoFrames;
      await video.play();
      await ended;
      const frames = video.getVideoPlaybackQuality().totalVideoFrames - before;
      expect(frames >= 5, `${name} played only ${frames} frames`);
      await video2D(video, SWAPPED, name + " at its end");
    } finally {
      URL.revokeObjectURL(video.src);
      video.removeAttribute("src");
      video.load();
    }
  }
}

// What the page itself shows. These live across the GPU process restart, and
// the WebGL ones keep the default antialiased, unpreserved drawing buffer.
const shown = {};
async function display(webgl, colors) {
  const twoD = document.querySelector("#two");
  shown.two ??= twoD.getContext("2d");
  await poll(() => !shown.two.isContextLost(), "2D canvas context");
  paint2D(shown.two, colors);
  const video = document.querySelector("video");
  if (!video.src) await loadClip(video, "vp8");
  await seek(video, colors === IMAGE ? .5 : 1.5);
  for (const kind of webgl ? KINDS : []) {
    if (!shown[kind]) {
      const gl = shown[kind] = document.querySelector("#" + kind).getContext(kind);
      expect(gl, kind + " context on the page");
      gl.canvas.addEventListener("webglcontextlost", e => e.preventDefault());
    }
    paintGL(shown[kind], colors);
    clean(shown[kind], kind + " on the page");
  }
}

const restarts = [];
function watchRestart(webgl) {
  for (const kind of webgl ? KINDS : []) {
    const gl = shown[kind], old = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, old);
    if (!gl.isTexture(old) || gl.isContextLost()) throw Error(kind + " was not live");
    const lost = event(gl.canvas, "webglcontextlost", kind + " loss after the restart");
    const restored = event(gl.canvas, "webglcontextrestored",
                           kind + " restore after the restart", 30000);
    restarts.push(Promise.all([lost, restored]).then(() => {
      expect(!gl.isContextLost() && !gl.isTexture(old), kind + " should come back empty");
      clean(gl, kind + " after the restart");
    }));
    restarts.at(-1).catch(() => {});  // Reported by the phase that awaits it.
  }
}

function renderer() {
  const gl = shown.webgl;
  return gl.getParameter(gl.getExtension("WEBGL_debug_renderer_info").UNMASKED_RENDERER_WEBGL);
}
async function unavailable() {
  for (const kind of KINDS) {
    const canvas = surface();
    let refused = false;
    canvas.addEventListener("webglcontextcreationerror", () => { refused = true; });
    expect(canvas.getContext(kind) === null, kind + " without a GL driver");
    expect(refused, kind + " creation error event");
  }
}

let report = null;
async function start(webgl, restarted) {
  report = null;
  checks = 0;
  const failures = [];
  const run = async (name, body) => {
    try {
      await body();
    } catch (e) {
      failures.push(`${name}: ${e.message}`);
    }
  };
  if (restarted) {
    for (const wait of restarts.splice(0)) await run("GPU restart", () => wait);
  }
  await run("display", () => display(webgl, restarted ? SWAPPED : IMAGE));
  await run("2D canvas", canvas2D);
  if (webgl) {
    for (const kind of KINDS) {
      for (const offscreen of [false, true]) {
        const name = kind + (offscreen ? " offscreen" : "");
        const each = (what, body) => run(`${name} ${what}`,
          async () => using(context(kind, surface(offscreen)), body));
        await each("textures and framebuffers", suite);
        await each("sources", sources);
        await each("multi draw", multiDraw);
        if (kind === "webgl2") await each("objects", webgl2Only);
        await run(name + " context loss", () => contextLoss(kind, offscreen));
      }
    }
  } else {
    await run("WebGL refusal", unavailable);
  }
  await run("video", () => videos(webgl));
  report = {checks, failures, renderer: webgl && shown.webgl ? renderer() : null};
}
