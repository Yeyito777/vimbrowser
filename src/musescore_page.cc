#include "musescore_downloader.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#if defined(__linux__) || defined(__APPLE__)
#include <dlfcn.h>
#endif

namespace vimbrowser {
namespace {

const std::string kMuseScoreMetadataScript = R"JS((function(){
function getTitle(){
  var og=document.querySelector('meta[property="og:title"]');
  if(og&&og.content) return og.content.trim();
  var ld=Array.from(document.querySelectorAll('script[type="application/ld+json"]')).map(function(s){try{return JSON.parse(s.textContent)}catch(e){return null}}).find(function(o){return o&&o['@type']==='MusicComposition'});
  if(ld&&ld.name) return String(ld.name).trim();
  return document.title.replace(/\s*Sheet Music.*$/,'').trim();
}
function getScoreId(){
  var meta=document.querySelector("meta[property='al:ios:url']")
    || document.querySelector("meta[property='al:android:url']")
    || document.querySelector("meta[property='og:url']");
  var txt=(meta&&meta.content)||'';
  var m=txt.match(/(\d+)(?:\D*)$/);
  if(!m) throw new Error('could not determine score id');
  return +m[1];
}
function getPageCount(){
  var body=document.body ? document.body.outerHTML : '';
  var m=body.match(/\d+ of (\d+) pages/);
  if(m) return +m[1];
  m=body.match(/Pages<\/h3><\/th><td><div[\w =\"]+>(\d+)</);
  if(m) return +m[1];
  var cls=document.querySelector('#jmuse-scroller-component')?.firstChild?.classList?.[0];
  if(cls){
    var n=document.querySelectorAll('.'+cls).length;
    if(n) return n;
  }
  var img=document.querySelector('img[src*=score_]');
  var className=img&&img.parentElement&&img.parentElement.className;
  if(className){
    var count=document.getElementsByClassName(className).length;
    if(count) return count;
  }
  throw new Error('could not determine page count');
}
function getBundleUrl(){
  var urls=Array.from(document.querySelectorAll('script[src],link[href]')).map(function(e){return e.src||e.href});
  var url=urls.find(function(u){return /https:\/\/musescore\.com\/static\/public\/build\/[\w\/]+\/\d+\/\d+\.\w+\.js/.test(u)});
  if(!url) throw new Error('could not find MuseScore bundle url');
  return url;
}
function buildTokenGenerator(){
  var url=getBundleUrl();
  var x=new XMLHttpRequest();
  x.open('GET', url, false);
  x.send(null);
  if(x.status !== 200) throw new Error('failed to fetch MuseScore bundle: '+x.status);
  var script=x.responseText;
  var randomToken=(script.match(/"([\W\w]{1,50})"\)\.substr\(0, *4\)/)||[])[1];
  var parts=script.split(/, *(\d+): *(?:function)*\([\w,]{1,8}\)(?: *=> *|)\{/);
  var functionNumber=null;
  for(var i=0;i<parts.length;i++){
    if(parts[i].includes('_digestsize') && parts[i].includes('_blocksize')){
      functionNumber=parts[i-1];
      break;
    }
  }
  if(!randomToken || !functionNumber) throw new Error('failed to reconstruct MuseScore token generator');
  script=script.replace(/\(self\.[^}]*(?=\{(\d+):)/,'(function (modules) { var installedModules = {}; function __webpack_require__(moduleId) { if (installedModules[moduleId]) { return installedModules[moduleId].exports; } var module = installedModules[moduleId] = { i: moduleId, l: false, exports: {} }; modules[moduleId].call(module.exports, module, module.exports, __webpack_require__); module.l = true; return module.exports; } __webpack_require__.m = modules; __webpack_require__.c = installedModules; return __webpack_require__(__webpack_require__.s = '+functionNumber+'); })(');
  script=script.replace(/}}]\)/,'}})');
  script=script.replace(/_digestsize=(\d+),\w+\.exports=function\(/, function(match, a){ return '_digestsize='+a+',window.generateToken=function(' });
  new Function(script)();
  return function(id, type, index){
    return window.generateToken(String(id)+type+String(index)+randomToken).substring(0, 4);
  };
}
function getSignedImageUrl(id, index, getToken){
  var token=getToken(id, 'img', index);
  var x=new XMLHttpRequest();
  x.open('GET', '/api/jmuse?id='+id+'&index='+index+'&type=img', false);
  x.setRequestHeader('Authorization', token);
  x.send(null);
  if(x.status !== 200) throw new Error('MuseScore image API returned '+x.status+' for page '+(index+1));
  var data=JSON.parse(x.responseText);
  if(!data || !data.info || !data.info.url) throw new Error('missing signed url for page '+(index+1));
  return data.info.url;
}
var scoreId=getScoreId();
var pageCount=getPageCount();
var getToken=buildTokenGenerator();
var urls=[];
for(var i=0;i<pageCount;i++) urls.push(getSignedImageUrl(scoreId, i, getToken));
return JSON.stringify({scoreId: scoreId, title: getTitle(), pageCount: pageCount, urls: urls});
})())JS";

}  // namespace

const std::string& MuseScoreMetadataScript() {
  return kMuseScoreMetadataScript;
}

std::filesystem::path DefaultMuseScoreDownloadDirectory() {
  if (const char* configured = std::getenv("MUSESCORE_DOWNLOAD_DIR");
      configured && configured[0]) {
    return configured;
  }
  if (const char* home = std::getenv("HOME"); home && home[0]) {
    return std::filesystem::path(home) / "Desktop" / "musescore-sheets";
  }
  return std::filesystem::current_path() / "musescore-sheets";
}

#if defined(__linux__) || defined(__APPLE__)
// curl, librsvg and what they need are 37 libraries on Linux. Load them for a
// download, not at every start.
MuseScorePdfResult DownloadMuseScorePdf(
    const std::string& title,
    const std::vector<std::string>& urls,
    const std::filesystem::path& download_directory,
    const MuseScoreProgressCallback& progress) {
  using Download = void (*)(
      const std::string&, const std::vector<std::string>&,
      const std::filesystem::path&, const MuseScoreProgressCallback&,
      MuseScorePdfResult*);
#if defined(__APPLE__)
  constexpr char kLibrary[] =
      "@executable_path/../Frameworks/libvimbrowser-musescore.dylib";
#else
  // Found through the executable's $ORIGIN run path.
  constexpr char kLibrary[] = "libvimbrowser-musescore.so";
#endif
  // Never closed: loading it again returns the same library.
  void* const library = dlopen(kLibrary, RTLD_NOW | RTLD_LOCAL);
  const auto download = reinterpret_cast<Download>(
      library ? dlsym(library, "VimbrowserDownloadMuseScorePdf") : nullptr);
  MuseScorePdfResult result;
  if (!download) {
    // For example a package it needs was removed since the build.
    const char* reason = dlerror();
    result.error = "the MuseScore library could not be loaded: " +
                   std::string(reason ? reason : "unknown error");
    return result;
  }
  download(title, urls, download_directory, progress, &result);
  return result;
}
#endif

}  // namespace vimbrowser
