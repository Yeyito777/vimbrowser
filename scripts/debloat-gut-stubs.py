#!/usr/bin/env python3
"""Gut Chromium .cc files into link stubs: keep every definition's signature,
drop what it references. vimbrowser never constructs Chrome's browser window
(Browser, BrowserView, TabFeatures, ...), but CEF and kept code still name
those classes, so their files stay as stubs instead of being deleted.

  debloat-gut-stubs.py FILE.cc [--keep-anon] [--keep-fn NAME ...] > NEW.cc
  debloat-gut-stubs.py --regen BASE_REV [FILE ...]
      # rewrite FILEs (default: every file in GUTTED below) from their
      # BASE_REV originals; BASE_REV must predate the stubbing (stubs are on
      # main now, so for files stubbed earlier use the commit before them)

* Top-level function definitions (signature at column 0, body closed by "}"
  at column 0) keep their signature; bodies become `{}` (void),
  `{ return {}; }` or `{ NOTREACHED(); }` (destructors, references, types with
  no default constructor).
* Out-of-line constructors are dropped (nothing constructs a gutted class).
* Anonymous namespaces and file-static helpers are dropped, unless
  --keep-anon (for files whose kept classes derive from anonymous helpers).
* --keep-fn NAME keeps functions by name, Class::Name, `class:Nested` (all
  members of a nested class) or a signature prefix such as
  'GoBack(content::WebContents'.
Run --regen after rebasing onto upstream changes to these files.
"""
import os, re, subprocess, sys

CHROMIUM = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'backend', 'chromium')
KEEP_FN = ('CanZoomIn CanZoomOut CanResetZoom GoBack(content::WebContents '
           'CanGoBack(content::WebContents CanGoForward(content::WebContents '
           'GoForward(content::WebContents Exit GetCreationStatusForProfile '
           'TabFeatures::TabFeatures '
           'class:CreateParams').split()
KEEP_ANON = {'chrome/browser/ui/views/toolbar/app_menu.cc',
             'chrome/browser/ui/views/frame/picture_in_picture_browser_frame_view.cc'}
GUTTED = """
chrome/browser/ui/browser.cc
chrome/browser/ui/browser_window/internal/browser_window_features.cc
chrome/browser/ui/tabs/tab_features.cc
chrome/browser/ui/browser_command_controller.cc
chrome/browser/ui/browser_commands.cc
chrome/browser/ui/browser_actions.cc
chrome/browser/ui/views/frame/browser_view.cc
chrome/browser/ui/views/side_panel/customize_chrome/customize_chrome_utils.cc
chrome/browser/ui/views/frame/immersive_mode_controller.cc
chrome/browser/ui/views/side_panel/side_panel_util.cc
chrome/browser/ui/views/tabs/vertical/vertical_tab_strip_metrics.cc
chrome/browser/ui/views/frame/picture_in_picture_browser_frame_view.cc
chrome/browser/ui/views/frame/browser_widget.cc
chrome/browser/ui/views/page_action/page_action_controller.cc
chrome/browser/ui/views/side_panel/history_clusters/history_clusters_side_panel_coordinator.cc
chrome/browser/ui/views/location_bar/location_bar_view.cc
chrome/browser/ui/views/bookmarks/bookmark_drag_drop_views.cc
chrome/browser/ui/views/side_panel/extensions/extension_side_panel_utils.cc
chrome/browser/ui/views/side_panel/side_panel_content_proxy.cc
chrome/browser/ui/views/omnibox/omnibox_popup_closer.cc
chrome/browser/ui/views/toolbar/app_menu.cc
chrome/browser/ui/views/location_bar/location_bar_util.cc
chrome/browser/ui/views/frame/contents_web_view.cc
chrome/browser/ui/views/frame/browser_frame_view_linux.cc
chrome/browser/ui/views/bookmarks/bookmark_editor_view.cc
chrome/browser/ui/views/bookmarks/bookmark_account_storage_move_dialog.cc
chrome/browser/ui/views/tabs/tab/tab_icon.cc
chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.cc
chrome/browser/ui/views/toolbar/toolbar_controller.cc
chrome/browser/ui/views/profiles/profile_customization_bubble_sync_controller.cc
chrome/browser/ui/views/profiles/batch_upload_dialog_view.cc
chrome/browser/ui/views/profiles/dice_web_signin_interception_bubble_view.cc
chrome/browser/ui/views/profiles/avatar_toolbar_button.cc
chrome/browser/ui/views/profiles/avatar_toolbar_button_state_manager.cc
chrome/browser/ui/views/search_engine_choice/search_engine_choice_dialog_view.cc
""".split()
# Members dropped from the headers; vimbrowser has no BackToOpenerController
# (a TabFeatures feature).
POST = {
'chrome/browser/ui/browser.cc': [
    # No paint preview browser side (and ENABLE_PAINT_PREVIEW is off).
    ('''#if BUILDFLAG(ENABLE_PAINT_PREVIEW)
#include "components/paint_preview/browser/paint_preview_client.h"  // nogncheck
#endif

''', ''),
],
'chrome/browser/ui/tabs/tab_features.cc': [
    ('#include "chrome/browser/enterprise/reporting/saas_usage/saas_usage_navigation_observer.h"\n', ''),
    # No Task Manager.
    ('#include "chrome/browser/task_manager/web_contents_tags.h"\n', ''),
    # No Chrome Sync sessions router.
    ('#include "chrome/browser/sync/sessions/sync_sessions_router_tab_helper.h"\n#include "chrome/browser/sync/sessions/sync_sessions_web_contents_router_factory.h"\n', ''),
    ('#include "chrome/browser/enterprise/data_protection/data_protection_navigation_controller.h"\n', ''),
],
'chrome/browser/ui/views/frame/browser_view.cc': [
    # No NTP footer.
    ('#include "chrome/browser/ui/views/new_tab_footer/footer_web_view.h"\n', ''),
    ('#include "chrome/browser/enterprise/data_protection/data_protection_navigation_observer.h"\n'
     '#include "chrome/browser/enterprise/watermark/settings.h"\n'
     '#include "chrome/browser/enterprise/watermark/watermark_view.h"\n', ''),
],
'chrome/browser/ui/browser_window/internal/browser_window_features.cc': [
    # No NTP footer.
    ('#include "chrome/browser/ui/views/new_tab_footer/footer_controller.h"\n', ''),
    ('#include "chrome/browser/enterprise/data_protection/data_protection_ui_controller.h"\n', ''),
    # No Chrome Sync sessions.
    ('#include "chrome/browser/ui/sync/browser_synced_window_delegate.h"\n', ''),
    ('#include "chrome/browser/ui/startup/default_browser_prompt/pin_infobar/pin_infobar_controller.h"\n', ''),
],
'chrome/browser/ui/browser_command_controller.cc': [
    ('#include "chrome/browser/ui/startup/default_browser_prompt/default_browser_prompt_manager.h"\n'
     '#include "chrome/browser/ui/startup/default_browser_prompt/default_browser_prompt_prefs.h"\n', ''),
],
'chrome/browser/ui/browser_commands.cc': [
    # No Lens region search (ENABLE_LENS_DESKTOP_GOOGLE_BRANDED_FEATURES is off).
    ('#include "chrome/browser/lens/region_search/lens_region_search_controller.h"\n'
     '#include "chrome/browser/lens/region_search/lens_region_search_helper.h"\n', ''),
    ("""  return web_contents &&
         (web_contents->GetController().CanGoBack() ||
          back_to_opener::BackToOpenerController::CanGoBackToOpener(
              web_contents));""",
     """  return web_contents && web_contents->GetController().CanGoBack();"""),
    ("""    return;
  }

  // If no regular back navigation, try back-to-opener.
  back_to_opener::BackToOpenerController::GoBackToOpener(web_contents);
}""", """    return;
  }
}"""),
    # No Task Manager.
    ("""bool CanOpenTaskManager() {
  return {};
}

void OpenTaskManager(BrowserWindowInterface* bwi,
                     task_manager::StartAction start_action) {}

""", ''),
]}

if sys.argv[1:2] == ['--regen']:
    base = sys.argv[2]
    for f in sys.argv[3:] or GUTTED:
        orig = subprocess.run(['git', 'show', f'{base}:./{f}'], cwd=CHROMIUM, check=True,
                              capture_output=True, text=True).stdout
        tmp = os.path.join(CHROMIUM, f + '.orig-tmp')
        open(tmp, 'w').write(orig)
        args = [sys.executable, os.path.abspath(__file__), tmp] + \
            (['--keep-anon'] if f in KEEP_ANON else []) + ['--keep-fn'] + KEEP_FN
        out = subprocess.run(args, check=True, capture_output=True, text=True).stdout
        os.remove(tmp)
        for a, b in POST.get(f, []):
            assert a in out, (f, a[:60])
            out = out.replace(a, b)
        open(os.path.join(CHROMIUM, f), 'w').write(out)
    sys.exit(0)

import re, sys

src = open(sys.argv[1]).read().split('\n')
keep_fn = set(sys.argv[sys.argv.index('--keep-fn') + 1:]) if '--keep-fn' in sys.argv else set()
# Keep every definition of a nested value class (e.g. Browser::CreateParams).
keep_cls = {k[len('class:'):] for k in keep_fn if k.startswith('class:')}
# Keep one overload: --keep-fn 'GoBack(content::WebContents' (matched on the
# whitespace-free signature).
keep_sig = {k.replace(' ', '') for k in keep_fn if '(' in k}
keep_anon = '--keep-anon' in sys.argv
if keep_anon:
    keep_fn.discard('--keep-anon')
# Return types that have no default constructor (or are references).
NOTREACHED_RET = re.compile(r'(&$|\bAutoReset\b|\bScoped\w*\b(?!.*[*>]$)|^ui::\w*Event$)')
out = []
pragma_done = False
i = 0
n = len(src)

def strip_code(l):
    code = re.sub(r'//.*', '', l)
    code = re.sub(r'"(\\.|[^"\\])*"', '""', code)
    return re.sub(r"'(\\.|[^'\\])*'", "''", code)

def skip_block(i, body_line=None):
    """From a line opening a block at column 0, return index after its closing
    '}'. Braces are counted only in the first branch of #if/#else chains."""
    depth = 0
    pp = []  # per nesting level: True while in a non-first branch
    while i < n:
        l = src[i]
        st = l.strip()
        if st.startswith('#'):
            d = st[1:].strip()
            if d.startswith('if'):
                pp.append(False)
            elif d.startswith(('else', 'elif')) and pp:
                pp[-1] = True
            elif d.startswith('endif') and pp:
                pp.pop()
            i += 1
            continue
        if any(pp):
            i += 1
            continue
        code = re.sub(r'//.*', '', l)
        code = re.sub(r'"(\\.|[^"\\])*"', '""', code)
        code = re.sub(r"'(\\.|[^'\\])*'", "''", code)
        depth += code.count('{') - code.count('}')
        i += 1
        if depth <= 0 and '}' in code and (body_line is None or i > body_line):
            return i
    return i

START_SKIP = ('#', '//', 'namespace', '}', 'using ', 'class ', 'struct ', 'enum ', 'BEGIN_', 'END_', 'DEFINE_', 'DECLARE_', 'ADD_', 'static_assert', 'extern ', 'typedef ', 'BASE_FEATURE', 'IMPLEMENT_', 'WEB_CONTENTS_USER_DATA_KEY_IMPL', 'DOCUMENT_USER_DATA_KEY_IMPL', 'template <>')
while i < n:
    l = src[i]
    md = re.match(r'^((?:\w+::)*)(~?)(\w+)::(~?)(\w+)\(\) = default;$', l)
    if (md and md.group(3) == md.group(5) and md.group(3) not in keep_cls and
            not (not md.group(4) and f'{md.group(3)}::{md.group(3)}' in keep_fn)):
        cls = md.group(3)
        if md.group(4):
            out.append(f'{md.group(1)}{cls}::~{cls}() {{\n  NOTREACHED();\n}}')
        else:
            out.append(f'// vimbrowser: gutted ({cls} is never constructed).')
        i += 1
        continue
    if not keep_anon and (l.startswith('namespace {') or re.match(r'^namespace\s*\{', l)):
        j = skip_block(i)
        out.append('// vimbrowser: gutted (anonymous-namespace helpers dropped).')
        i = j
        continue
    if keep_anon and not pragma_done and re.match(r'^namespace\s*\{', l):
        out.append('// vimbrowser: helpers below are only used by gutted code.')
        out.append('#pragma clang diagnostic ignored "-Wunused-function"')
        out.append('#pragma clang diagnostic ignored "-Wunused-const-variable"')
        out.append('#pragma clang diagnostic ignored "-Wunused-member-function"')
        out.append('#pragma clang diagnostic ignored "-Wunneeded-internal-declaration"')
        pragma_done = True
    if not l or l[0].isspace() or l.startswith(START_SKIP) or l.startswith('#'):
        out.append(l); i += 1; continue
    # Accumulate a candidate signature up to the line that opens a body or ends with ';'
    j = i; sig = []; paren = 0
    while j < n:
        sig.append(src[j])
        s = strip_code(src[j]).rstrip()
        paren += s.count('(') - s.count(')')
        if paren <= 0 and (s.endswith(';') or s.endswith('{') or s.endswith('}')):
            break
        j += 1
    text = '\n'.join(sig)
    flat = re.sub(r'::\s+', '::', ' '.join(x.strip() for x in sig))
    code_end = re.sub(r'//.*', '', sig[-1]).rstrip()
    if not code_end.endswith('{') or '(' not in flat or re.match(r'^\s*(class|struct|enum|union)\b', flat):
        out.extend(sig); i = j + 1; continue
    # function definition (possibly a ctor with init list: '{' at end of last init line)
    end = skip_block(i, j)
    # find the declarator: text up to the first '(' at depth 0 following a name
    m = re.search(r'([~\w:<>,\s\*&]*?)((?:\w+::)*~?\w+|operator\S+)\s*\(', flat)
    qname = m.group(2) if m else ''
    prefix = flat[:m.start(2)].strip() if m else ''
    static_comment = i > 0 and src[i - 1].strip() == '// static'
    is_static_file = prefix.startswith('static ') or prefix.startswith('static\n')
    parts = qname.split('::')
    is_ctor = len(parts) >= 2 and parts[-1] == parts[-2].split('<')[0]
    is_dtor = len(parts) >= 2 and parts[-1].startswith('~')
    name = parts[-1]
    if qname in keep_fn or name in keep_fn or any(k in flat.replace(' ', '') for k in keep_sig) or (len(parts) >= 2 and parts[-2] in keep_cls):
        out.extend(src[i:end]); i = end; continue
    if is_static_file:
        out.append('// vimbrowser: gutted (file-static helper dropped).')
        i = end; continue
    if is_ctor:
        out.append(f'// vimbrowser: gutted ({qname} is never constructed).')
        i = end; continue
    # signature without body/initializers: cut at the ')' closing the params (plus qualifiers)
    # take sig text up to the last '{' on the opening line j
    head = '\n'.join(src[i:j + 1])
    head = head[:head.rfind('{')].rstrip()
    ret = prefix.replace('static ', '').strip()
    ret = re.sub(r'\b(inline|virtual|explicit|constexpr)\b', '', ret).strip()
    member = len(parts) >= 2 and not static_comment
    if is_dtor or NOTREACHED_RET.search(ret):
        body = '{\n  NOTREACHED();\n}'
    elif ret == 'void':
        body = '{}'
    else:
        body = '{\n  return {};\n}'
    # drop "override"/"final" never present out-of-line; keep const/noexcept
    out.append(head + ' ' + body)
    i = end
print('\n'.join(out))
