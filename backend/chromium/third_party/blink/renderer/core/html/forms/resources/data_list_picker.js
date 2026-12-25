'use strict';
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The suggestions of a <datalist>. The field keeps the keyboard and tells this
// document which entry is selected; the pointer reports back through
// pagePopupController.

const global = {
  params: null
};

const MAX_ROWS = 20;
// Unless the field itself is wider. In DIP.
const MAX_WIDTH = 480;

let list = null;
let selected = null;
let selectedByPointer = false;
let pointerPosition = null;

function initialize(params) {
  global.params = params;
  list = $('main');
  const scale = params.scaleFactor;
  document.body.classList.toggle('rtl', params.isRTL);
  list.style.fontFamily = params.fontFamily;
  list.style.fontSize = params.fontSize + 'px';
  const style = document.createElement('style');
  style.textContent = `[role=option] {
      min-height: ${Math.round(24 * scale)}px;
      padding: ${Math.round(4 * scale)}px ${Math.round(6 * scale)}px; }`;
  document.head.appendChild(style);
  update(params);

  window.addEventListener('message', event => update(JSON.parse(event.data)));
  window.addEventListener('mousemove', handleMouseMove);
  document.documentElement.addEventListener('mouseleave', () => {
    if (selectedByPointer)
      selectByPointer(-1);
  });
  window.addEventListener('mousedown', event => event.preventDefault());
  window.addEventListener('click', event => {
    const row = rowOf(event);
    if (row) {
      pagePopupController.setValueAndClosePopup(
          0, String(row.index), /* is_keyboard_event= */ false);
    }
  });
}

function rowOf(event) {
  return event.target.closest('[role=option]');
}

function handleMouseMove(event) {
  // An event also comes when the list opens or scrolls under a resting pointer.
  const position = event.screenX + ',' + event.screenY;
  const moved = pointerPosition !== null && pointerPosition !== position;
  pointerPosition = position;
  const row = rowOf(event);
  if (moved && row && row.index !== selected) {
    selectByPointer(row.index);
  }
}

function selectByPointer(index) {
  select(index, /* byPointer= */ true);
  pagePopupController.setValue(String(index));
}

function update(message) {
  if (message.items) {
    global.params.anchorRectInScreen = message.anchorRectInScreen;
    list.replaceChildren(...message.items.map(createRow));
    list.scrollTop = 0;
    selected = null;
    fixWindowSize();
  }
  select(message.selected);
}

function createRow(item, index) {
  const row = createElement('div');
  row.role = 'option';
  row.index = index;
  row.appendChild(createElement('bdi', '', item.value));
  if (item.label)
    row.appendChild(createElement('bdi', 'label', item.label));
  return row;
}

function select(index, byPointer = false) {
  if (index === selected)
    return;
  if (list.children[selected])
    list.children[selected].ariaSelected = null;
  selected = index;
  selectedByPointer = byPointer;
  const row = list.children[index];
  if (row) {
    row.ariaSelected = 'true';
    if (!byPointer)
      row.scrollIntoView({block: 'nearest'});
  }
}

function fixWindowSize() {
  const scale = global.params.scaleFactor;
  const anchorWidth = global.params.anchorRectInScreen.width;
  list.style.width = list.style.height = '';
  const border = list.offsetHeight - list.clientHeight;
  const height = list.offsetHeight;
  const rowHeight = list.firstChild.offsetHeight;
  const maxHeight = Math.min(height, rowHeight * MAX_ROWS + border);
  const width = list.offsetWidth / scale;
  const scrollbar = getScrollbarWidth() / scale;
  const widthFor = scrolls => Math.max(
      anchorWidth, Math.min(MAX_WIDTH, width + (scrolls ? scrollbar : 0)));
  const place = scrolls => adjustWindowRect(
      widthFor(scrolls), maxHeight / scale, anchorWidth, 0,
      /* allowOverlapWithAnchor= */ false);
  let rect = place(maxHeight < height);
  // Little room on the screen shortens the list too.
  if (rect.height * scale < height)
    rect = place(true);
  list.style.width = (rect.width * scale) + 'px';
  list.style.height = (rect.height * scale) + 'px';
  setWindowRect(rect);
}
