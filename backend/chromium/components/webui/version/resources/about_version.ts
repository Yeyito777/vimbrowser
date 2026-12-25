// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Note: The handle* functions below are called internally on promise
// resolution, unlike the other return* functions, which are called
// asynchronously by the host.

// clang-format off

import '/strings.m.js';

import {sendWithPromise} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import {getRequiredElement} from 'chrome://resources/js/util.js';
// clang-format on


/**
 * Promise resolution handler for the executable and profile paths to display.
 * @param execPath The executable path to display.
 * @param profilePath The profile path to display.
 */
function handlePathInfo(
    {execPath, profilePath, modulePath, userDataPath}: {
      execPath: string,
      profilePath: string,
      modulePath: string,
      userDataPath: string,
    }) {
  getRequiredElement('executable_path').textContent = execPath;
  getRequiredElement('profile_path').textContent = profilePath;
  getRequiredElement('module_path').textContent = modulePath;
  getRequiredElement('user_data_path').textContent = userDataPath;
}



async function copyVersionToClipboard() {
  await navigator.clipboard.writeText(
      getRequiredElement('copy-content').innerText);
  announceCopy('copy_notice');
}

/**
 * Announce the copy action when screen reader is on.
 * @param id The id string for the notice.
 */
function announceCopy(id: string) {
  const messagesDiv = getRequiredElement('messages');
  messagesDiv.innerHTML = window.trustedTypes!.emptyHTML;

  // <if expr="is_macosx">
  // VoiceOver on Mac does not seem to consistently read out the contents of
  // a static alert element. Toggling the role of alert seems to force VO
  // to consistently read out the messages.
  messagesDiv.removeAttribute('role');
  messagesDiv.setAttribute('role', 'alert');
  // </if>

  const div = document.createElement('div');
  div.innerText = loadTimeData.getString(id);
  messagesDiv.append(div);
}

/* All the work we do onload. */
function initialize() {


  chrome.send('requestVersionInfo');
  sendWithPromise('requestPathInfo').then(handlePathInfo);

  if (getRequiredElement('sanitizer').textContent !== '') {
    getRequiredElement('sanitizer-section').hidden = false;
  }

  getRequiredElement('copy-to-clipboard')
      .addEventListener('click', copyVersionToClipboard);
}

document.addEventListener('DOMContentLoaded', initialize);
