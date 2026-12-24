#include "browser_client.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "browser_font_settings.h"
#include "browser_window.h"
#include "config.h"
#include "json_output.h"
#include "include/cef_app.h"
#include "include/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_response.h"
#include "include/cef_response_filter.h"
#include "include/internal/vimbrowser_private_api.h"

namespace vimbrowser {

struct BrowserClient::NetworkRequestRecord {
  mutable std::mutex mutex;
  uint64_t id = 0;
  uint64_t cef_request_id = 0;
  std::string url;
  std::string method;
  cef_resource_type_t resource_type = RT_SUB_RESOURCE;
  bool is_navigation = false;
  bool is_download = false;
  std::string request_initiator;
  std::vector<std::pair<std::string, std::string>> request_headers;
  std::string request_body;
  bool request_body_truncated = false;
  int status = 0;
  std::string status_text;
  std::string mime_type;
  std::string response_url;
  std::vector<std::pair<std::string, std::string>> response_headers;
  std::string response_body;
  bool response_body_truncated = false;
  cef_urlrequest_status_t request_status = UR_UNKNOWN;
  int64_t received_content_length = 0;
  bool completed = false;
  std::chrono::steady_clock::time_point start =
      std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point end = start;
};

// Materialized on first capture or wait. IDs are contiguous inside
// the live range, including after clearing the log or evicting older entries.
struct BrowserClient::NetworkLog {
  struct Wait {
    std::string prefix;
    uint64_t after;
    uint64_t ticket;
    std::function<void(std::string)> reply;
    bool Matches(const NetworkRequestRecord& request) const {
      return request.id > after && request.url.starts_with(prefix);
    }
    void Match(const NetworkRequestRecord& request);
  };
  std::unique_ptr<Wait> wait;
  std::deque<std::shared_ptr<NetworkRequestRecord>> records;
  std::unordered_map<uint64_t, std::shared_ptr<NetworkRequestRecord>> active;
};

namespace {

constexpr size_t kNetworkLogLimit = 1000;
constexpr size_t kNetworkBodyLimit = 1024 * 1024;
constexpr size_t kNetworkRequestBodyLimit = 256 * 1024;

std::string LowerAscii(std::string value) {
  std::transform(
      value.begin(), value.end(), value.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

bool ParseBooleanSwitchValue(std::string_view value, bool fallback) {
  if (value == "1" || value == "true" || value == "yes" || value == "on") {
    return true;
  }
  if (value == "0" || value == "false" || value == "no" || value == "off") {
    return false;
  }
  return fallback;
}

bool NativeContentBlockingEnabled() {
  static const bool enabled = [] {
    bool result = true;
    if (const char *env = std::getenv("VIMBROWSER_CONTENT_BLOCKING");
        env && *env) {
      result = ParseBooleanSwitchValue(LowerAscii(env), result);
    }
    CefRefPtr<CefCommandLine> command_line =
        CefCommandLine::GetGlobalCommandLine();
    if (command_line &&
        command_line->HasSwitch("disable-vimbrowser-content-blocking")) {
      result = false;
    }
    return result;
  }();
  return enabled;
}

bool NativeNetworkCaptureEnabled() {
  static const bool enabled = [] {
    bool result = false;
    if (const char *env = std::getenv("VIMBROWSER_NETWORK_CAPTURE");
        env && *env) {
      result = ParseBooleanSwitchValue(LowerAscii(env), result);
    }
    CefRefPtr<CefCommandLine> command_line =
        CefCommandLine::GetGlobalCommandLine();
    if (command_line &&
        command_line->HasSwitch("enable-vimbrowser-network-capture")) {
      result = true;
    }
    if (command_line &&
        command_line->HasSwitch("disable-vimbrowser-network-capture")) {
      result = false;
    }
    return result;
  }();
  return enabled;
}

bool HeaderNameEquals(std::string_view left, std::string_view right) {
  return left.size() == right.size() &&
         std::equal(left.begin(), left.end(), right.begin(),
                    [](unsigned char a, unsigned char b) {
                      return std::tolower(a) == std::tolower(b);
                    });
}

bool IsContextManagedRequestHeader(std::string_view name) {
  return HeaderNameEquals(name, "cookie") || HeaderNameEquals(name, "host") ||
         HeaderNameEquals(name, "content-length");
}

bool SameHttpOrigin(std::string_view template_url,
                    std::string_view derived_url) {
  CefURLParts template_parts;
  CefURLParts derived_parts;
  if (!CefParseURL(std::string(template_url), template_parts) ||
      !CefParseURL(std::string(derived_url), derived_parts)) {
    return false;
  }
  const std::string template_scheme =
      LowerAscii(CefString(&template_parts.scheme).ToString());
  const std::string derived_scheme =
      LowerAscii(CefString(&derived_parts.scheme).ToString());
  if ((template_scheme != "http" && template_scheme != "https") ||
      derived_scheme != template_scheme) {
    return false;
  }
  return CefString(&template_parts.origin).ToString() ==
         CefString(&derived_parts.origin).ToString();
}

bool HostIsOrSubdomain(std::string_view host, std::string_view domain) {
  if (host == domain) {
    return true;
  }
  return host.size() > domain.size() &&
         host.compare(host.size() - domain.size(), domain.size(), domain) ==
             0 &&
         host[host.size() - domain.size() - 1] == '.';
}

std::string HostFromUrl(std::string_view url) {
  size_t start = 0;
  if (const size_t scheme = url.find("://"); scheme != std::string_view::npos) {
    start = scheme + 3;
  }
  const size_t authority_end = url.find_first_of("/?#", start);
  std::string_view authority = authority_end == std::string_view::npos
                                   ? url.substr(start)
                                   : url.substr(start, authority_end - start);
  if (const size_t at = authority.rfind('@'); at != std::string_view::npos) {
    authority.remove_prefix(at + 1);
  }
  if (!authority.empty() && authority.front() == '[') {
    const size_t close = authority.find(']');
    if (close != std::string_view::npos) {
      authority = authority.substr(1, close - 1);
    }
  } else if (const size_t colon = authority.find(':');
             colon != std::string_view::npos) {
    authority = authority.substr(0, colon);
  }
  while (!authority.empty() && authority.back() == '.') {
    authority.remove_suffix(1);
  }
  return LowerAscii(std::string(authority));
}

bool IsChatgptUrl(std::string_view url) {
  const std::string host = HostFromUrl(url);
  return HostIsOrSubdomain(host, "chatgpt.com") ||
         HostIsOrSubdomain(host, "chat.openai.com");
}

bool IsChatgptAuthUrl(std::string_view url) {
  const std::string host = HostFromUrl(url);
  return HostIsOrSubdomain(host, "auth.openai.com");
}

int HexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

std::string UrlDecodeQueryComponent(std::string_view value) {
  std::string out;
  out.reserve(value.size());
  for (size_t i = 0; i < value.size(); ++i) {
    const char c = value[i];
    if (c == '+') {
      out.push_back(' ');
      continue;
    }
    if (c == '%' && i + 2 < value.size()) {
      const int hi = HexValue(value[i + 1]);
      const int lo = HexValue(value[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(c);
  }
  return out;
}

bool UrlQueryParam(std::string_view url, std::string_view name,
                   std::string *value_out) {
  const size_t question = url.find('?');
  if (question == std::string_view::npos) {
    return false;
  }
  const size_t fragment = url.find('#', question + 1);
  const std::string_view query =
      fragment == std::string_view::npos
          ? url.substr(question + 1)
          : url.substr(question + 1, fragment - question - 1);
  size_t pos = 0;
  while (pos <= query.size()) {
    const size_t amp = query.find('&', pos);
    const std::string_view part = amp == std::string_view::npos
                                      ? query.substr(pos)
                                      : query.substr(pos, amp - pos);
    const size_t equals = part.find('=');
    const std::string decoded_name = UrlDecodeQueryComponent(
        equals == std::string_view::npos ? part : part.substr(0, equals));
    if (decoded_name == name) {
      if (value_out) {
        *value_out = UrlDecodeQueryComponent(equals == std::string_view::npos
                                                 ? std::string_view()
                                                 : part.substr(equals + 1));
      }
      return true;
    }
    if (amp == std::string_view::npos) {
      break;
    }
    pos = amp + 1;
  }
  return false;
}

bool HasNonWhitespace(std::string_view value) {
  return std::any_of(value.begin(), value.end(),
                     [](unsigned char c) { return !std::isspace(c); });
}

bool ExtractChatgptAutosubmitPrompt(std::string_view url, std::string *prompt) {
  if (!IsChatgptUrl(url)) {
    return false;
  }

  std::string token;
  if (!UrlQueryParam(url, "vimbrowser_autosend", &token) ||
      token != ChatgptAutosendToken()) {
    return false;
  }

  std::string value;
  if ((!UrlQueryParam(url, "vimbrowser_prompt", &value) &&
       !UrlQueryParam(url, "q", &value) &&
       !UrlQueryParam(url, "prompt", &value)) ||
      !HasNonWhitespace(value)) {
    return false;
  }

  if (prompt) {
    *prompt = std::move(value);
  }
  return true;
}

bool IsChatgptAutosubmitQueryParam(std::string_view encoded_name) {
  const std::string name = UrlDecodeQueryComponent(encoded_name);
  return name == "vimbrowser_prompt" || name == "vimbrowser_autosend" ||
         name == "q" || name == "prompt";
}

bool StripChatgptAutosubmitQueryParams(std::string_view url,
                                       std::string *stripped_url) {
  const size_t question = url.find('?');
  if (question == std::string_view::npos) {
    return false;
  }
  const size_t fragment = url.find('#', question + 1);
  const std::string_view query =
      fragment == std::string_view::npos
          ? url.substr(question + 1)
          : url.substr(question + 1, fragment - question - 1);

  bool removed = false;
  std::string kept_query;
  size_t pos = 0;
  while (pos <= query.size()) {
    const size_t amp = query.find('&', pos);
    const std::string_view part = amp == std::string_view::npos
                                      ? query.substr(pos)
                                      : query.substr(pos, amp - pos);
    const size_t equals = part.find('=');
    const std::string_view name =
        equals == std::string_view::npos ? part : part.substr(0, equals);

    if (IsChatgptAutosubmitQueryParam(name)) {
      removed = true;
    } else if (!part.empty()) {
      if (!kept_query.empty()) {
        kept_query.push_back('&');
      }
      kept_query.append(part.data(), part.size());
    }

    if (amp == std::string_view::npos) {
      break;
    }
    pos = amp + 1;
  }

  if (!removed) {
    return false;
  }

  std::string out(url.substr(0, question));
  if (!kept_query.empty()) {
    out.push_back('?');
    out += kept_query;
  }
  if (fragment != std::string_view::npos) {
    out.append(url.substr(fragment));
  }
  if (stripped_url) {
    *stripped_url = std::move(out);
  }
  return true;
}

bool ShouldOpenDispositionInTab(
    CefRequestHandler::WindowOpenDisposition disposition) {
  switch (disposition) {
  case CEF_WOD_SINGLETON_TAB:
  case CEF_WOD_NEW_FOREGROUND_TAB:
  case CEF_WOD_NEW_BACKGROUND_TAB:
  case CEF_WOD_NEW_POPUP:
  case CEF_WOD_NEW_WINDOW:
  case CEF_WOD_OFF_THE_RECORD:
  case CEF_WOD_SWITCH_TO_TAB:
    return true;
  default:
    return false;
  }
}

std::string BuildChatgptAutoSubmitScript(std::string_view prompt,
                                         std::string_view key) {
  std::ostringstream script;
  script << "(()=>{\n"
         << "'use strict';\n"
         << "const prompt=\"" << JsonEscape(prompt) << "\";\n"
         << "const key=\"" << JsonEscape(key) << "\";\n"
         << R"JS(
const doneKey='vimbrowser:chatgpt-autosubmit:done:'+key;
if(!prompt||sessionStorage.getItem(doneKey)==='1'||window.__vimbrowserChatgptAutoSubmitKey===key)return;
window.__vimbrowserChatgptAutoSubmitKey=key;
let attempts=0;
let composerFilled=false;
function visible(el){
  if(!el||!el.isConnected)return false;
  const style=getComputedStyle(el);
  if(style.display==='none'||style.visibility==='hidden')return false;
  const rect=el.getBoundingClientRect();
  return rect.width>0&&rect.height>0;
}
function disabled(el){return !el||el.disabled||el.getAttribute('aria-disabled')==='true';}
function firstVisible(selectors,root){
  root=root||document;
  for(const selector of selectors){
    for(const el of root.querySelectorAll(selector)){
      if(visible(el)&&!disabled(el)&&!el.readOnly)return el;
    }
  }
  return null;
}
function findComposer(){
  return firstVisible([
    'textarea#prompt-textarea',
    'textarea[data-testid="prompt-textarea"]',
    'textarea[placeholder*="Message"]',
    '#prompt-textarea[contenteditable="true"]',
    '[data-testid="prompt-textarea"][contenteditable="true"]',
    '[contenteditable="true"][aria-label*="Message"]',
    '[contenteditable="true"][role="textbox"]'
  ],document);
}
function readComposer(el){
  if(!el)return '';
  if('value' in el)return el.value||'';
  return el.innerText||el.textContent||'';
}
function fireInput(el,data,inputType){
  let event;
  try{event=new InputEvent('input',{bubbles:true,composed:true,inputType:inputType||'insertText',data});}
  catch(_){event=new Event('input',{bubbles:true});}
  el.dispatchEvent(event);
  el.dispatchEvent(new Event('change',{bubbles:true}));
}
function setNativeValue(el,value){
  const proto=Object.getPrototypeOf(el);
  const descriptor=Object.getOwnPropertyDescriptor(proto,'value')||
    Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value')||
    Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value');
  if(descriptor&&descriptor.set)descriptor.set.call(el,value);
  else el.value=value;
}
function fillComposer(el,value){
  el.focus({preventScroll:false});
  if('value' in el){
    setNativeValue(el,value);
    fireInput(el,value);
    return;
  }
  const selection=getSelection();
  const range=document.createRange();
  range.selectNodeContents(el);
  selection.removeAllRanges();
  selection.addRange(range);
  let inserted=false;
  try{inserted=document.execCommand('insertText',false,value);}catch(_){}
  if(!inserted){
    while(el.firstChild)el.removeChild(el.firstChild);
    for(const line of value.split('\n')){
      const p=document.createElement('p');
      if(line)p.textContent=line;
      else p.appendChild(document.createElement('br'));
      el.appendChild(p);
    }
  }
  fireInput(el,value);
}
function clearComposer(el){
  if(!el)return;
  el.focus({preventScroll:true});
  if('value' in el){
    setNativeValue(el,'');
    fireInput(el,'','deleteContentBackward');
    return;
  }
  const selection=getSelection();
  const range=document.createRange();
  range.selectNodeContents(el);
  selection.removeAllRanges();
  selection.addRange(range);
  let deleted=false;
  try{deleted=document.execCommand('delete',false,null);}catch(_){ }
  if(!deleted){
    while(el.firstChild)el.removeChild(el.firstChild);
    const p=document.createElement('p');
    p.appendChild(document.createElement('br'));
    el.appendChild(p);
  }
  fireInput(el,'','deleteContentBackward');
}
function uniqueRoots(composer){
  const roots=[];
  const add=(el)=>{if(el&&!roots.includes(el))roots.push(el);};
  add(composer&&composer.closest('form'));
  add(composer&&composer.closest('[data-testid*="composer"]'));
  let node=composer;
  for(let i=0;node&&i<8;++i,node=node.parentElement)add(node);
  add(document);
  return roots;
}
function findSendButton(composer){
  const selectors=[
    'button[data-testid="send-button"]',
    'button[data-testid="composer-submit-button"]',
    'button[aria-label="Send prompt"]',
    'button[aria-label="Send message"]',
    'button[aria-label*="Send"]',
    'button[type="submit"]'
  ];
  for(const root of uniqueRoots(composer)){
    const button=firstVisible(selectors,root);
    if(button)return button;
  }
  for(const button of document.querySelectorAll('button')){
    const label=(button.getAttribute('aria-label')||button.title||button.textContent||'').toLowerCase();
    if(label.includes('send')&&visible(button)&&!disabled(button))return button;
  }
  return null;
}
function scrubUrl(){
  try{
    const url=new URL(location.href);
    if(!url.searchParams.has('vimbrowser_autosend'))return;
    url.searchParams.delete('q');
    url.searchParams.delete('prompt');
    url.searchParams.delete('vimbrowser_prompt');
    url.searchParams.delete('vimbrowser_autosend');
    history.replaceState(history.state,document.title,url.pathname+url.search+url.hash);
  }catch(_){}
}
let postSubmitScrubberStarted=false;
function startPostSubmitScrubber(){
  if(postSubmitScrubberStarted)return;
  postSubmitScrubberStarted=true;
  const expected=prompt.trim();
  const deadline=Date.now()+15000;
  let timer=0;
  const clean=()=>{
    const composer=findComposer();
    if(composer&&readComposer(composer).trim()===expected)clearComposer(composer);
    if(Date.now()>=deadline&&timer)clearInterval(timer);
  };
  setTimeout(clean,500);
  timer=setInterval(clean,500);
}
function markDone(){
  sessionStorage.setItem(doneKey,'1');
  scrubUrl();
  startPostSubmitScrubber();
}
function attempt(){
  ++attempts;
  const composer=findComposer();
  if(!composer)return false;
  if(!composerFilled||readComposer(composer).trim()!==prompt.trim()){
    fillComposer(composer,prompt);
    composerFilled=true;
  }
  const button=findSendButton(composer);
  if(button){
    button.click();
    markDone();
    return true;
  }
  const form=composer.closest('form');
  if(form&&attempts>8){
    try{if(typeof form.requestSubmit==='function'){form.requestSubmit();markDone();return true;}}catch(_){}
    try{if(form.dispatchEvent(new Event('submit',{bubbles:true,cancelable:true}))){markDone();return true;}}catch(_){}
  }
  return false;
}
const timer=setInterval(()=>{if(attempt()||attempts>=360)clearInterval(timer);},250);
setTimeout(()=>{if(attempt())clearInterval(timer);},50);
})();
)JS";
  return script.str();
}

std::string_view ResourceTypeName(cef_resource_type_t type) {
  switch (type) {
  case RT_MAIN_FRAME:
    return "main_frame";
  case RT_SUB_FRAME:
    return "sub_frame";
  case RT_STYLESHEET:
    return "stylesheet";
  case RT_SCRIPT:
    return "script";
  case RT_IMAGE:
    return "image";
  case RT_FONT_RESOURCE:
    return "font";
  case RT_SUB_RESOURCE:
    return "sub_resource";
  case RT_OBJECT:
    return "object";
  case RT_MEDIA:
    return "media";
  case RT_WORKER:
    return "worker";
  case RT_SHARED_WORKER:
    return "shared_worker";
  case RT_PREFETCH:
    return "prefetch";
  case RT_FAVICON:
    return "favicon";
  case RT_XHR:
    return "xhr";
  case RT_PING:
    return "ping";
  case RT_SERVICE_WORKER:
    return "service_worker";
  case RT_CSP_REPORT:
    return "csp_report";
  case RT_PLUGIN_RESOURCE:
    return "plugin_resource";
  default:
    return "unknown";
  }
}

std::string_view URLRequestStatusName(cef_urlrequest_status_t status) {
  switch (status) {
  case UR_UNKNOWN:
    return "unknown";
  case UR_SUCCESS:
    return "success";
  case UR_IO_PENDING:
    return "io_pending";
  case UR_CANCELED:
    return "canceled";
  case UR_FAILED:
    return "failed";
  default:
    return "unknown";
  }
}

std::vector<std::pair<std::string, std::string>>
RequestHeaders(CefRefPtr<CefRequest> request) {
  std::vector<std::pair<std::string, std::string>> out;
  if (!request) {
    return out;
  }
  CefRequest::HeaderMap headers;
  request->GetHeaderMap(headers);
  for (const auto &[name, value] : headers) {
    out.emplace_back(name.ToString(), value.ToString());
  }
  return out;
}

std::vector<std::pair<std::string, std::string>>
ResponseHeaders(CefRefPtr<CefResponse> response) {
  std::vector<std::pair<std::string, std::string>> out;
  if (!response) {
    return out;
  }
  CefResponse::HeaderMap headers;
  response->GetHeaderMap(headers);
  for (const auto &[name, value] : headers) {
    out.emplace_back(name.ToString(), value.ToString());
  }
  return out;
}

void AppendHeaders(std::string &out,
                   const std::vector<std::pair<std::string, std::string>> &headers) {
  out += '[';
  for (size_t i = 0; i < headers.size(); ++i) {
    if (i) out += ',';
    out += R"({"name":")";
    AppendJsonEscaped(out, headers[i].first);
    out += R"(","value":")";
    AppendJsonEscaped(out, headers[i].second);
    out += R"("})";
  }
  out += ']';
}

std::string PostDataPreview(CefRefPtr<CefPostData> post_data, bool *truncated) {
  if (truncated) {
    *truncated = false;
  }
  if (!post_data) {
    return {};
  }

  std::string body;
  CefPostData::ElementVector elements;
  post_data->GetElements(elements);
  for (CefRefPtr<CefPostDataElement> element : elements) {
    if (!element) {
      continue;
    }
    if (element->GetType() == PDE_TYPE_BYTES) {
      const size_t bytes = element->GetBytesCount();
      const size_t remaining = body.size() < kNetworkRequestBodyLimit
                                   ? kNetworkRequestBodyLimit - body.size()
                                   : 0;
      const size_t take = std::min(bytes, remaining);
      if (take > 0) {
        const size_t old_size = body.size();
        body.resize(old_size + take);
        element->GetBytes(take, body.data() + old_size);
      }
      if (take < bytes && truncated) {
        *truncated = true;
      }
    } else if (element->GetType() == PDE_TYPE_FILE) {
      const std::string file = element->GetFile().ToString();
      const std::string marker = "[file:" + file + "]";
      const size_t remaining = body.size() < kNetworkRequestBodyLimit
                                   ? kNetworkRequestBodyLimit - body.size()
                                   : 0;
      body.append(marker.data(), std::min(marker.size(), remaining));
      if (truncated) {
        *truncated = true;
      }
    }
  }
  if (post_data->HasExcludedElements() && truncated) {
    *truncated = true;
  }
  return body;
}

// Write into the caller's buffer, including for a full rolling log. Never
// hold the log mutex while serializing or invoke the reply under a record lock.
void AppendRecord(std::string &out, const BrowserClient::NetworkRequestRecord &record,
                  bool detail) {
  std::lock_guard lock(record.mutex);
  const double duration_ms =
      record.completed
          ? std::chrono::duration<double, std::milli>(record.end - record.start)
                .count()
          : -1.0;
  out += "{\"id\":";
  AppendJsonNumber(out, record.id);
  out += ",\"cef_request_id\":";
  AppendJsonNumber(out, record.cef_request_id);
  out += ",\"url\":";
  AppendJsonString(out, record.url);
  out += ",\"method\":";
  AppendJsonString(out, record.method);
  out += ",\"resource_type\":";
  AppendJsonString(out, ResourceTypeName(record.resource_type));
  out += ",\"resource_type_code\":";
  AppendJsonNumber(out, static_cast<int>(record.resource_type));
  out += ",\"request_initiator\":";
  AppendJsonString(out, record.request_initiator);
  out += ",\"is_navigation\":";
  AppendJsonBool(out, record.is_navigation);
  out += ",\"is_download\":";
  AppendJsonBool(out, record.is_download);
  out += ",\"status\":";
  AppendJsonNumber(out, record.status);
  out += ",\"status_text\":";
  AppendJsonString(out, record.status_text);
  out += ",\"mime_type\":";
  AppendJsonString(out, record.mime_type);
  out += ",\"response_url\":";
  AppendJsonString(out, record.response_url);
  out += ",\"complete\":";
  AppendJsonBool(out, record.completed);
  out += ",\"request_status\":";
  AppendJsonString(out, URLRequestStatusName(record.request_status));
  out += ",\"received_content_length\":";
  AppendJsonNumber(out, record.received_content_length);
  out += ",\"body_size\":";
  AppendJsonNumber(out, record.response_body.size());
  out += ",\"body_truncated\":";
  AppendJsonBool(out, record.response_body_truncated);
  out += ",\"duration_ms\":";
  AppendJsonNumber(out, duration_ms, 6);
  if (detail) {
    out += ",\"request_headers\":";
    AppendHeaders(out, record.request_headers);
    out += ",\"response_headers\":";
    AppendHeaders(out, record.response_headers);
    out += ",\"request_body\":\"";
    AppendJsonEscaped(out, record.request_body);
    out += "\",\"request_body_size\":";
    AppendJsonNumber(out, record.request_body.size());
    out += ",\"request_body_truncated\":";
    AppendJsonBool(out, record.request_body_truncated);
  }
  out += '}';
}

class CaptureResponseFilter final : public CefResponseFilter {
public:
  explicit CaptureResponseFilter(
      std::shared_ptr<BrowserClient::NetworkRequestRecord> record)
      : record_(std::move(record)) {}

  bool InitFilter() override { return true; }

  FilterStatus Filter(void *data_in, size_t data_in_size, size_t &data_in_read,
                      void *data_out, size_t data_out_size,
                      size_t &data_out_written) override {
    data_in_read = 0;
    data_out_written = 0;
    if (!data_in || data_in_size == 0) {
      return RESPONSE_FILTER_DONE;
    }
    if (!data_out || data_out_size == 0) {
      return RESPONSE_FILTER_NEED_MORE_DATA;
    }

    const size_t take = std::min(data_in_size, data_out_size);
    std::memcpy(data_out, data_in, take);
    data_in_read = take;
    data_out_written = take;

    if (record_) {
      std::lock_guard<std::mutex> lock(record_->mutex);
      const size_t remaining =
          record_->response_body.size() < kNetworkBodyLimit
              ? kNetworkBodyLimit - record_->response_body.size()
              : 0;
      const size_t capture = std::min(take, remaining);
      if (capture > 0) {
        record_->response_body.append(static_cast<const char *>(data_in),
                                      capture);
      }
      if (capture < take) {
        record_->response_body_truncated = true;
      }
    }

    return take == data_in_size ? RESPONSE_FILTER_DONE
                                : RESPONSE_FILTER_NEED_MORE_DATA;
  }

private:
  std::shared_ptr<BrowserClient::NetworkRequestRecord> record_;

  IMPLEMENT_REFCOUNTING(CaptureResponseFilter);
  DISALLOW_COPY_AND_ASSIGN(CaptureResponseFilter);
};

} // namespace

void BrowserClient::NetworkLog::Wait::Match(const NetworkRequestRecord& request) {
  std::string out = R"({"matched":true,"timed_out":false,"request":)";
  AppendRecord(out, request, false);
  out += '}';
  reply(std::move(out));
}

BrowserClient::BrowserClient(BrowserWindow *owner) : owner_(owner) {}
BrowserClient::~BrowserClient() = default;

bool BrowserClient::OnBeforeUnloadDialog(
    CefRefPtr<CefBrowser>,
    const CefString&,
    bool,
    CefRefPtr<CefJSDialogCallback> callback) {
  // Vimbrowser never blocks navigation, reload, or close on beforeunload.
  // Continuing through CEF's native handler prevents the tab-modal leave-page
  // prompt from being created at all.
  callback->Continue(true, CefString());
  return true;
}

void BrowserClient::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  browser_ = browser;
  // Publish settings before any navigation, including popup adoption. Network
  // capture can already be armed when materializing a dormant tab.
  UpdateRequestPolicy();
  if (owner_) {
    owner_->OnClientBrowserCreated(this);
  }
}

bool BrowserClient::DoClose(CefRefPtr<CefBrowser> browser) {
  CefRefPtr<BrowserClient> keep_alive(this);
  if (owner_ && owner_->OnClientDoClose(this)) {
    return true;
  }
  return false;
}

void BrowserClient::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  CefRefPtr<BrowserClient> keep_alive(this);
  browser_ = nullptr;
  EndNetworkWait(0, "ERR tab has no client\n");
  if (owner_) {
    owner_->OnClientBeforeClose(this);
  }
}

bool BrowserClient::OnFileDialog(
    CefRefPtr<CefBrowser> browser,
    FileDialogMode mode,
    const CefString& title,
    const CefString& default_file_path,
    const std::vector<CefString>& accept_filters,
    const std::vector<CefString>& accept_extensions,
    const std::vector<CefString>& accept_descriptions,
    CefRefPtr<CefFileDialogCallback> callback) {
  uint64_t activation_nonce_high = 0;
  uint64_t activation_nonce_low = 0;
  const bool has_activation_nonce =
      browser &&
      CefBrowserHost::VimbrowserGetCurrentFileDialogActivationNonce(
          browser->GetIdentifier(), activation_nonce_high,
          activation_nonce_low);
  return owner_ && owner_->OnClientFileDialog(
                       this, browser, mode, accept_filters, accept_extensions,
                       has_activation_nonce, activation_nonce_high,
                       activation_nonce_low,
                       std::move(callback));
}

void BrowserClient::DetachOwner() {
  owner_ = nullptr;
  EndNetworkWait(0, "ERR tab has no client\n");
}

void BrowserClient::OnLoadStart(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefFrame> frame,
                                TransitionType transition_type) {
  if (owner_) {
    owner_->CancelMediaPermissionRequestsForClient(this, frame);
  }
  if (frame && frame->IsMain()) {
    const std::string url = frame->GetURL().ToString();
    std::string prompt;
    if (ExtractChatgptAutosubmitPrompt(url, &prompt)) {
      pending_chatgpt_autosubmit_prompt_ = std::move(prompt);
      pending_chatgpt_autosubmit_key_ =
          "chatgpt:" + std::to_string(++chatgpt_autosubmit_sequence_);
    } else if (!IsChatgptUrl(url) && !IsChatgptAuthUrl(url)) {
      pending_chatgpt_autosubmit_prompt_.clear();
      pending_chatgpt_autosubmit_key_.clear();
    }
    if (owner_) {
      owner_->OnClientLoadStart(this, url);
    }
  }
}

void BrowserClient::OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                                         bool isLoading,
                                         bool canGoBack,
                                         bool canGoForward) {
  if (owner_) {
    owner_->OnClientLoadingStateChange(this, isLoading, canGoBack,
                                       canGoForward);
  }
}

void BrowserClient::OnLoadEnd(CefRefPtr<CefBrowser> browser,
                              CefRefPtr<CefFrame> frame, int httpStatusCode) {
  if (frame && frame->IsMain()) {
    if (browser && !pending_chatgpt_autosubmit_prompt_.empty() &&
        !pending_chatgpt_autosubmit_key_.empty() &&
        IsChatgptUrl(frame->GetURL().ToString())) {
      frame->ExecuteJavaScript(
          BuildChatgptAutoSubmitScript(pending_chatgpt_autosubmit_prompt_,
                                       pending_chatgpt_autosubmit_key_),
          frame->GetURL(), 0);
    }
    if (owner_) {
      owner_->OnClientLoadEnd(this);
    }
  }
}

void BrowserClient::OnAddressChange(CefRefPtr<CefBrowser> browser,
                                    CefRefPtr<CefFrame> frame,
                                    const CefString &url) {
  if (owner_ && frame && frame->IsMain()) {
    owner_->OnClientAddressChange(this, url.ToString());
  }
}

void BrowserClient::OnAudioStateChanged(CefRefPtr<CefBrowser>, bool audible) {
  if (owner_) owner_->OnClientAudioStateChanged(this, audible);
}

void BrowserClient::OnPointerLockChanged(CefRefPtr<CefBrowser> browser,
                                         bool locked) {
  if (owner_) owner_->OnClientPointerLockChanged(this, browser, locked);
}

void BrowserClient::OnTitleChange(CefRefPtr<CefBrowser> browser,
                                  const CefString& title) {
  if (owner_) {
    owner_->OnClientTitleChange(this, title.ToString());
  }
}

bool BrowserClient::OnSetFocus(CefRefPtr<CefBrowser>,
                               FocusSource source) {
  return owner_ && !owner_->CanClientReceiveFocus(this, source);
}

bool BrowserClient::GetRootWindowScreenRect(CefRefPtr<CefBrowser> browser,
                                            CefRect &rect) {
  return owner_ && owner_->GetRootWindowScreenRectForClient(this, rect);
}

void BrowserClient::OnLoadError(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefFrame> frame, ErrorCode error_code,
                                const CefString &error_text,
                                const CefString &failed_url) {
  // An aborted navigation leaves the page in place. Any other error replaces
  // it without a load start.
  if (owner_ && error_code != ERR_ABORTED) {
    owner_->CancelMediaPermissionRequestsForClient(this, frame);
  }
  if (!frame->IsMain()) {
    return;
  }
  if (owner_ && error_code != ERR_ABORTED) {
    owner_->OnClientPageReplaced(this);
  }

  std::cerr << "vimbrowser: load failed: " << failed_url.ToString() << " "
            << error_text.ToString() << std::endl;
}

bool BrowserClient::OnBeforePopup(
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
    const CefString &target_url, const CefString &target_frame_name,
    CefLifeSpanHandler::WindowOpenDisposition target_disposition,
    bool user_gesture, const CefPopupFeatures &popupFeatures,
    CefWindowInfo &windowInfo, CefRefPtr<CefClient> &client,
    CefBrowserSettings &settings,
    bool *no_javascript_access) {
  if (!owner_) {
    return true;
  }

  // Document Picture-in-Picture is intentionally a distinct floating media
  // surface, not an ordinary web popup. Leave it on CEF's narrowly retained
  // native PIP path; every other popup keeps its real browsing context but is
  // attached to the vimbrowser tab strip when its client gets OnAfterCreated.
  if (target_disposition == CEF_WOD_NEW_PICTURE_IN_PICTURE) {
    client = nullptr;
    return false;
  }

  settings.tab_to_links = STATE_ENABLED;
  ApplyBrowserFontSettings(settings);

  CefRefPtr<BrowserClient> popup_client = new BrowserClient(owner_);
  client = popup_client;
  const bool activate = user_gesture &&
                        target_disposition != CEF_WOD_NEW_BACKGROUND_TAB;
  return owner_->OnClientBeforePopup(this, popup_client,
                                     target_url.ToString(), activate);
}

bool BrowserClient::OnOpenURLFromTab(
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
    const CefString &target_url,
    CefRequestHandler::WindowOpenDisposition target_disposition,
    bool user_gesture) {
  if (!owner_) {
    return false;
  }
  if (!ShouldOpenDispositionInTab(target_disposition)) {
    return false;
  }

  const bool activate = user_gesture &&
                        target_disposition != CEF_WOD_NEW_BACKGROUND_TAB;
  return owner_->OnClientBeforePopup(this, nullptr, target_url.ToString(),
                                     activate);
}

bool BrowserClient::OnConsoleMessage(CefRefPtr<CefBrowser> browser,
                                     cef_log_severity_t level,
                                     const CefString &message,
                                     const CefString &source, int line) {
  const std::string text = message.ToString();
  if (!source.ToString().empty()) {
    return false;
  }

  constexpr std::string_view kOpenTabPrefix =
      "__vimbrowser_native_hint_open_tab__";
  if (text.rfind(kOpenTabPrefix, 0) == 0) {
    if (owner_) {
      owner_->OnNativeHintOpenTab(this, text.substr(kOpenTabPrefix.size()));
    }
    return true;
  }
  constexpr std::string_view kScrollTargetPrefix =
      "__vimbrowser_native_hint_scroll_target__";
  if (text.rfind(kScrollTargetPrefix, 0) == 0) {
    const std::string payload = text.substr(kScrollTargetPrefix.size());
    if (owner_) {
      char *end = nullptr;
      const long x = std::strtol(payload.c_str(), &end, 10);
      if (end && *end == ',') {
        char *y_end = nullptr;
        const long y = std::strtol(end + 1, &y_end, 10);
        if (y_end != end + 1) {
          bool is_page_scroller = false;
          bool is_pdf_viewport = false;
          if (*y_end == ',') {
            char *page_end = nullptr;
            const long page = std::strtol(y_end + 1, &page_end, 10);
            is_page_scroller = page_end != y_end + 1 && page != 0;
            if (page_end && *page_end == ',') {
              char *pdf_end = nullptr;
              const long pdf = std::strtol(page_end + 1, &pdf_end, 10);
              is_pdf_viewport = pdf_end != page_end + 1 && pdf != 0;
            }
          }
          owner_->OnNativeHintScrollTarget(this, static_cast<int>(x),
                                           static_cast<int>(y),
                                           is_page_scroller, is_pdf_viewport);
        }
      }
    }
    return true;
  }
  if (text == "__vimbrowser_native_hint_focused_editable__") {
    if (owner_) {
      owner_->OnNativeHintFocusedEditable(this);
    }
    return true;
  }
  if (text == "__vimbrowser_native_hints_stopped__") {
    if (owner_) {
      owner_->OnNativeHintsStopped(this);
    }
    return true;
  }
  return false;
}

void BrowserClient::OnEditableFocusChanged(CefRefPtr<CefBrowser>,
                                           CefRefPtr<CefFrame> frame,
                                           const CefString &purpose) {
  if (owner_) owner_->OnEditableFocusChanged(this, frame, purpose.ToString());
}

void BrowserClient::OnDocumentAvailableInMainFrame(CefRefPtr<CefBrowser>) {
  if (owner_) owner_->NotifyPageReady(tab_id_);
}

void BrowserClient::OnRenderProcessTerminated(CefRefPtr<CefBrowser>,
                                              TerminationStatus status,
                                              int error_code,
                                              const CefString &error_string) {
  std::cerr << "vimbrowser: page crashed: tab " << tab_id_ << " status "
            << status << " " << error_string.ToString() << " (" << error_code
            << ")" << std::endl;
  if (owner_) owner_->OnClientPageCrashed(this);
}

bool BrowserClient::OnBeforeBrowse(CefRefPtr<CefBrowser> browser,
                                   CefRefPtr<CefFrame> frame,
                                   CefRefPtr<CefRequest> request,
                                   bool user_gesture, bool is_redirect) {
  (void)browser;
  (void)user_gesture;
  (void)is_redirect;

  if (!frame || !frame->IsMain() || !request) {
    return false;
  }

  const std::string url = request->GetURL().ToString();
  std::string prompt;
  if (!ExtractChatgptAutosubmitPrompt(url, &prompt)) {
    return false;
  }

  pending_chatgpt_autosubmit_prompt_ = std::move(prompt);
  pending_chatgpt_autosubmit_key_ =
      "chatgpt:" + std::to_string(++chatgpt_autosubmit_sequence_);

  std::string stripped_url;
  if (!StripChatgptAutosubmitQueryParams(url, &stripped_url) ||
      stripped_url == url) {
    return false;
  }

  frame->LoadURL(stripped_url);
  return true;
}

bool BrowserClient::OnRequestMediaAccessPermission(
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
    const CefString &requesting_origin, uint32_t requested_permissions,
    CefRefPtr<CefMediaAccessCallback> callback) {
  CefRefPtr<BrowserClient> keep_alive(this);
  if (owner_) {
    return owner_->OnClientMediaAccessRequest(this, browser, frame,
                                              requesting_origin,
                                              requested_permissions, callback);
  }

  if (callback) {
    callback->Continue(CEF_MEDIA_PERMISSION_NONE);
  }
  return true;
}

bool BrowserClient::OnPreKeyEvent(CefRefPtr<CefBrowser> browser,
                                  const CefKeyEvent &event,
                                  CefEventHandle os_event,
                                  bool *is_keyboard_shortcut) {
  if (owner_ && owner_->HandleBrowserKeyEvent(event)) {
    return true;
  }

  if (event.type != KEYEVENT_RAWKEYDOWN) {
    return false;
  }

  const bool ctrl = event.modifiers & EVENTFLAG_CONTROL_DOWN;
  const bool shift = event.modifiers & EVENTFLAG_SHIFT_DOWN;

  // Ctrl+Shift+I opens/focuses the docked DevTools surface just like Chromium.
  if (ctrl && shift && event.windows_key_code == 'I') {
    ShowDevTools();
    return true;
  }

  return false;
}

bool BrowserClient::OnKeyEvent(CefRefPtr<CefBrowser> browser,
                               const CefKeyEvent &event,
                               CefEventHandle os_event) {
  // An unhandled page key comes back asynchronously. Do not let Views
  // replay it into a command or search prompt opened in the meantime.
  return owner_ && owner_->IsCommandLineActive();
}

void BrowserClient::OnBeforeContextMenu(CefRefPtr<CefBrowser> browser,
                                        CefRefPtr<CefFrame> frame,
                                        CefRefPtr<CefContextMenuParams> params,
                                        CefRefPtr<CefMenuModel> model) {
  if (!owner_ || !model) {
    return;
  }

  // Replace Chromium/CEF's default Views MenuRunner popup with vimbrowser's
  // own chrome overlay. Keep a tiny placeholder model so CEF still calls
  // RunContextMenu(), but never let the default native menu display.
  model->Clear();
  model->AddItem(MENU_ID_USER_FIRST, "vimbrowser native context menu");
}

bool BrowserClient::RunContextMenu(
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
    CefRefPtr<CefContextMenuParams> params, CefRefPtr<CefMenuModel> model,
    CefRefPtr<CefRunContextMenuCallback> callback) {
  if (!owner_) {
    if (callback) {
      callback->Cancel();
    }
    return true;
  }

  return owner_->RunNativeContextMenu(this, browser, frame, params, callback);
}

bool BrowserClient::OnContextMenuCommand(CefRefPtr<CefBrowser> browser,
                                         CefRefPtr<CefFrame> frame,
                                         CefRefPtr<CefContextMenuParams> params,
                                         int command_id,
                                         cef_event_flags_t event_flags) {
  return owner_ && owner_->OnNativeContextMenuCommand(
                       this, browser, frame, params, command_id, event_flags);
}

void BrowserClient::OnContextMenuDismissed(CefRefPtr<CefBrowser> browser,
                                           CefRefPtr<CefFrame> frame) {
  if (owner_) {
    owner_->OnNativeContextMenuDismissed(this);
  }
}

CefRefPtr<CefResourceRequestHandler> BrowserClient::GetResourceRequestHandler(
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
    CefRefPtr<CefRequest> request, bool is_navigation, bool is_download,
    const CefString &request_initiator, bool &disable_default_handling) {
  disable_default_handling = false;
  if (!request) {
    return nullptr;
  }

  std::string request_url = request->GetURL().ToString();
  uint64_t generation;
  {
    std::lock_guard<std::mutex> lock(network_mutex_);
    if (!NativeNetworkCaptureEnabled() &&
        (!capture_prefix_ || !request_url.starts_with(*capture_prefix_))) {
      return nullptr;
    }
    generation = network_generation_;
  }

  auto record = std::make_shared<NetworkRequestRecord>();
  record->cef_request_id = request->GetIdentifier();
  record->url = std::move(request_url);
  record->method = request->GetMethod().ToString();
  record->resource_type = request->GetResourceType();
  record->is_navigation = is_navigation;
  record->is_download = is_download;
  record->request_initiator = request_initiator.ToString();
  record->request_headers = RequestHeaders(request);
  record->request_body =
      PostDataPreview(request->GetPostData(), &record->request_body_truncated);
  record->start = std::chrono::steady_clock::now();
  record->end = record->start;

  std::unique_ptr<NetworkLog::Wait> match;
  {
    std::lock_guard<std::mutex> lock(network_mutex_);
    // Clear or reconfiguration can race IO-thread header/body extraction.
    if (generation != network_generation_) {
      return nullptr;
    }
    if (!network_log_) {
      network_log_ = std::make_unique<NetworkLog>();
    }
    auto &log = *network_log_;
    record->id = ++latest_network_request_id_;
    log.records.push_back(record);
    if (log.records.size() > kNetworkLogLimit) {
      const auto &oldest = log.records.front();
      auto it = log.active.find(oldest->cef_request_id);
      if (it != log.active.end() && it->second == oldest) {
        log.active.erase(it);
      }
      log.records.pop_front();
    }
    if (record->cef_request_id != 0) {
      log.active[record->cef_request_id] = record;
    }
    if (log.wait && log.wait->Matches(*record)) {
      match = std::move(log.wait);
    }
  }
  if (match) match->Match(*record);
  return this;
}

bool BrowserClient::OnResourceResponse(CefRefPtr<CefBrowser> browser,
                                       CefRefPtr<CefFrame> frame,
                                       CefRefPtr<CefRequest> request,
                                       CefRefPtr<CefResponse> response) {
  if (auto record = request ? FindNetworkRecordByCefId(request->GetIdentifier())
                            : nullptr) {
    std::lock_guard<std::mutex> lock(record->mutex);
    record->response_headers = ResponseHeaders(response);
    if (response) {
      record->status = response->GetStatus();
      record->status_text = response->GetStatusText().ToString();
      record->mime_type = response->GetMimeType().ToString();
      record->response_url = response->GetURL().ToString();
    }
  }
  return false;
}

CefRefPtr<CefResponseFilter> BrowserClient::GetResourceResponseFilter(
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
    CefRefPtr<CefRequest> request, CefRefPtr<CefResponse> response) {
  auto record =
      request ? FindNetworkRecordByCefId(request->GetIdentifier()) : nullptr;
  if (!record) {
    return nullptr;
  }
  return new CaptureResponseFilter(record);
}

void BrowserClient::OnResourceLoadComplete(CefRefPtr<CefBrowser> browser,
                                           CefRefPtr<CefFrame> frame,
                                           CefRefPtr<CefRequest> request,
                                           CefRefPtr<CefResponse> response,
                                           URLRequestStatus status,
                                           int64_t received_content_length) {
  auto record =
      request ? FindNetworkRecordByCefId(request->GetIdentifier()) : nullptr;
  if (!record) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock(record->mutex);
    record->request_status = status;
    record->received_content_length = received_content_length;
    record->completed = true;
    record->end = std::chrono::steady_clock::now();
    if (record->response_headers.empty()) {
      record->response_headers = ResponseHeaders(response);
    }
    if (response) {
      record->status = response->GetStatus();
      record->status_text = response->GetStatusText().ToString();
      record->mime_type = response->GetMimeType().ToString();
      record->response_url = response->GetURL().ToString();
    }
  }
  std::lock_guard<std::mutex> lock(network_mutex_);
  if (network_log_) {
    network_log_->active.erase(record->cef_request_id);
  }
}

void BrowserClient::ShowDevTools() {
  if (!browser_) {
    return;
  }

  if (owner_) {
    owner_->ShowDevToolsForClient(this);
    return;
  }

  CefWindowInfo window_info;
  CefBrowserSettings settings;
  browser_->GetHost()->ShowDevTools(window_info, this, settings, CefPoint());
}

BrowserClient::FrameRate BrowserClient::frame_rate() const {
  FrameRate sample;
  if (browser_) {
    sample.fps = vimbrowser_frame_rate(browser_->GetIdentifier(),
                                       &sample.refresh_rate);
  }
  return sample;
}

bool BrowserClient::is_currently_audible() const {
  return browser_ && CefBrowserHost::VimbrowserBrowserIsCurrentlyAudible(
                         browser_->GetIdentifier());
}

void BrowserClient::SendBrowserCommandKeyEvent(const CefKeyEvent &event) {
  if (browser_) {
    CefBrowserHost::VimbrowserSendBrowserCommandKeyEvent(
        browser_->GetIdentifier(), event);
  }
}

std::shared_ptr<BrowserClient::NetworkRequestRecord>
BrowserClient::FindNetworkRecord(uint64_t request_id) const {
  std::lock_guard<std::mutex> lock(network_mutex_);
  if (!network_log_ || network_log_->records.empty()) {
    return nullptr;
  }
  const auto &records = network_log_->records;
  const uint64_t first = records.front()->id;
  if (request_id < first || request_id - first >= records.size()) {
    return nullptr;
  }
  return records[request_id - first];
}

std::shared_ptr<BrowserClient::NetworkRequestRecord>
BrowserClient::FindNetworkRecordByCefId(uint64_t cef_id) const {
  if (cef_id == 0) {
    return nullptr;
  }
  std::lock_guard<std::mutex> lock(network_mutex_);
  if (!network_log_) {
    return nullptr;
  }
  auto it = network_log_->active.find(cef_id);
  return it == network_log_->active.end() ? nullptr : it->second;
}

std::string BrowserClient::NetworkListJson() const {
  std::vector<std::shared_ptr<NetworkRequestRecord>> records;
  {
    std::lock_guard<std::mutex> lock(network_mutex_);
    if (network_log_) {
      const auto &log = network_log_->records;
      records.assign(log.begin(), log.end());
    }
  }

  std::string out;
  // A completed record has about 370 bytes of fields plus the URLs.
  out.reserve(16 + 480 * records.size());
  out += "{\"requests\":[";
  for (size_t i = 0; i < records.size(); ++i) {
    if (i) out += ',';
    AppendRecord(out, *records[i], false);
  }
  out += "]}";
  return out;
}

std::string BrowserClient::NetworkDetailJson(uint64_t request_id) const {
  auto record = FindNetworkRecord(request_id);
  if (!record) {
    return "ERR no such request\n";
  }
  std::string out;
  // The request body is fixed before the record is published.
  out.reserve(1024 + record->request_body.size());
  AppendRecord(out, *record, true);
  return out;
}

bool BrowserClient::NetworkBody(uint64_t request_id, std::string *body,
                                std::string *error) const {
  auto record = FindNetworkRecord(request_id);
  if (!record) {
    if (error)
      *error = "ERR no such request\n";
    return false;
  }
  std::lock_guard<std::mutex> lock(record->mutex);
  if (record->response_body.empty() && !record->completed) {
    if (error)
      *error = "ERR response body not available yet\n";
    return false;
  }
  if (body) {
    *body = record->response_body;
  }
  return true;
}

void BrowserClient::UpdateRequestPolicy() {
  if (browser_) {
    const bool capture = NativeNetworkCaptureEnabled() || capture_prefix_.has_value();
    vimbrowser_set_request_policy(browser_->GetIdentifier(),
                                   NativeContentBlockingEnabled(), capture);
  }
}

std::string BrowserClient::SetNetworkCapture(bool enabled,
                                             std::string url_prefix) {
  std::lock_guard<std::mutex> lock(network_mutex_);
  ++network_generation_;
  if (enabled) {
    capture_prefix_ = std::move(url_prefix);
  } else {
    capture_prefix_.reset();
  }
  UpdateRequestPolicy();
  return NetworkCaptureJsonLocked();
}

std::string BrowserClient::NetworkCaptureJson() const {
  std::lock_guard<std::mutex> lock(network_mutex_);
  return NetworkCaptureJsonLocked();
}

std::string BrowserClient::NetworkCaptureJsonLocked() const {
  std::ostringstream out;
  out << "{\"enabled\":" << (capture_prefix_ ? "true" : "false")
      << ",\"global_enabled\":"
      << (NativeNetworkCaptureEnabled() ? "true" : "false")
      << ",\"url_prefix\":\"" << (capture_prefix_ ? JsonEscape(*capture_prefix_) : "")
      << "\",\"latest_request_id\":" << latest_network_request_id_ << "}";
  return out.str();
}

bool BrowserClient::WaitForNetwork(std::string prefix, uint64_t after,
                                   uint64_t ticket,
                                   std::function<void(std::string)> reply) {
  NetworkLog::Wait wait{std::move(prefix), after, ticket, std::move(reply)};
  std::shared_ptr<NetworkRequestRecord> match;
  {
    // A request can arrive at any point between triggering a fetch and
    // entering this command. Scan and subscribe in one critical section.
    std::lock_guard lock(network_mutex_);
    if (!network_log_) network_log_ = std::make_unique<NetworkLog>();
    const auto& records = network_log_->records;
    for (auto it = records.rbegin(); it != records.rend(); ++it) {
      if ((*it)->id <= after) break;
      if (wait.Matches(**it)) {
        match = *it;
        break;
      }
    }
    if (!match && !network_log_->wait) {
      network_log_->wait = std::make_unique<NetworkLog::Wait>(std::move(wait));
      return true;
    }
  }
  if (match) {
    wait.Match(*match);
  } else {
    wait.reply("ERR network wait already pending\n");
  }
  return false;
}

void BrowserClient::EndNetworkWait(uint64_t ticket, const char* error) {
  std::unique_ptr<NetworkLog::Wait> wait;
  {
    std::lock_guard lock(network_mutex_);
    if (!network_log_ || !network_log_->wait) return;
    if (ticket && network_log_->wait->ticket != ticket) return;
    wait = std::move(network_log_->wait);
  }
  if (error) {
    wait->reply(error);
  } else {
    wait->reply("{\"matched\":false,\"timed_out\":true,\"after_request_id\":" +
                std::to_string(wait->after) + "}");
  }
}

void BrowserClient::ClearNetworkLog() {
  std::lock_guard<std::mutex> lock(network_mutex_);
  ++network_generation_;
  network_log_.reset();
}

CefRefPtr<CefRequest>
BrowserClient::BuildReplayRequest(uint64_t request_id,
                                  std::string *error) const {
  auto record = FindNetworkRecord(request_id);
  if (!record) {
    if (error)
      *error = "ERR no such request\n";
    return nullptr;
  }

  std::string url;
  std::string method;
  std::string body;
  bool request_body_truncated = false;
  std::vector<std::pair<std::string, std::string>> headers;
  {
    std::lock_guard<std::mutex> lock(record->mutex);
    url = record->url;
    method = record->method.empty() ? "GET" : record->method;
    body = record->request_body;
    request_body_truncated = record->request_body_truncated;
    headers = record->request_headers;
  }
  if (url.empty()) {
    if (error)
      *error = "ERR request has no url\n";
    return nullptr;
  }
  if (request_body_truncated) {
    if (error)
      *error = "ERR request body was truncated; cannot replay safely\n";
    return nullptr;
  }

  CefRequest::HeaderMap header_map;
  for (const auto &[name, value] : headers) {
    const std::string lower_name = [&] {
      std::string lower = name;
      std::transform(
          lower.begin(), lower.end(), lower.begin(),
          [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }();
    if (lower_name == "cookie" || lower_name == "host" ||
        lower_name == "content-length") {
      continue;
    }
    header_map.insert({name, value});
  }

  CefRefPtr<CefPostData> post_data;
  if (!body.empty()) {
    CefRefPtr<CefPostDataElement> element = CefPostDataElement::Create();
    element->SetToBytes(body.size(), body.data());
    post_data = CefPostData::Create();
    post_data->AddElement(element);
  }

  CefRefPtr<CefRequest> request = CefRequest::Create();
  request->Set(url, method, post_data, header_map);
  request->SetFlags(UR_FLAG_ALLOW_STORED_CREDENTIALS);
  request->SetFirstPartyForCookies(url);
  return request;
}

CefRefPtr<CefRequest>
BrowserClient::BuildDerivedRequest(uint64_t request_id,
                                   const NetworkRequestMutation &mutation,
                                   std::string *error) const {
  auto record = FindNetworkRecord(request_id);
  if (!record) {
    if (error) {
      *error = "ERR no such template request\n";
    }
    return nullptr;
  }

  std::string template_url;
  std::string url;
  std::string method;
  std::string body;
  bool request_body_truncated = false;
  std::vector<std::pair<std::string, std::string>> headers;
  {
    std::lock_guard<std::mutex> lock(record->mutex);
    template_url = record->url;
    url = mutation.url.value_or(record->url);
    method = mutation.method.value_or(record->method.empty() ? "GET"
                                                             : record->method);
    body = mutation.body.value_or(record->request_body);
    request_body_truncated = record->request_body_truncated;
    headers = record->request_headers;
  }
  if (template_url.empty() || url.empty()) {
    if (error) {
      *error = "ERR template or derived request has no url\n";
    }
    return nullptr;
  }
  if (!SameHttpOrigin(template_url, url)) {
    if (error) {
      *error = "ERR derived request URL must use the template HTTP(S) origin\n";
    }
    return nullptr;
  }
  if (!mutation.body.has_value() && request_body_truncated) {
    if (error) {
      *error =
          "ERR template request body was truncated; provide a body override\n";
    }
    return nullptr;
  }

  auto should_remove = [&mutation](std::string_view name) {
    if (IsContextManagedRequestHeader(name)) {
      return true;
    }
    return std::any_of(mutation.remove_headers.begin(),
                       mutation.remove_headers.end(),
                       [name](const std::string &removed) {
                         return HeaderNameEquals(name, removed);
                       });
  };
  headers.erase(std::remove_if(headers.begin(), headers.end(),
                               [&should_remove](const auto &header) {
                                 return should_remove(header.first);
                               }),
                headers.end());

  for (const auto &[name, value] : mutation.header_overrides) {
    if (IsContextManagedRequestHeader(name)) {
      if (error) {
        *error = "ERR Cookie, Host, and Content-Length are context-managed and "
                 "cannot be overridden\n";
      }
      return nullptr;
    }
    headers.erase(std::remove_if(headers.begin(), headers.end(),
                                 [&name](const auto &header) {
                                   return HeaderNameEquals(header.first, name);
                                 }),
                  headers.end());
    headers.emplace_back(name, value);
  }

  CefRequest::HeaderMap header_map;
  for (const auto &[name, value] : headers) {
    header_map.insert({name, value});
  }

  CefRefPtr<CefPostData> post_data;
  if (!body.empty()) {
    CefRefPtr<CefPostDataElement> element = CefPostDataElement::Create();
    element->SetToBytes(body.size(), body.data());
    post_data = CefPostData::Create();
    post_data->AddElement(element);
  }

  CefRefPtr<CefRequest> request = CefRequest::Create();
  request->Set(url, method, post_data, header_map);
  request->SetFlags(UR_FLAG_ALLOW_STORED_CREDENTIALS |
                    UR_FLAG_STOP_ON_REDIRECT);
  request->SetFirstPartyForCookies(url);
  return request;
}

} // namespace vimbrowser
