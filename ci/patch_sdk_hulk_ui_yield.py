"""Bound SDL wake dispatch on the pinned SDK; preserve explicit/final drains."""
from pathlib import Path
import sys

HEADER = 'include/rex/ui/windowed_app_context.h'
COMMON = 'src/ui/windowed_app_context.cpp'
SDL = 'src/ui/windowed_app_context_sdl.cpp'
PATCHES = {
    HEADER: (
        ('  void ExecutePendingFunctionsFromUIThread() { ExecutePendingFunctionsFromUIThread(false); }',
         '  void ExecutePendingFunctionsFromUIThread() { ExecutePendingFunctionsFromUIThread(false); }\n'
         '  // One SDL wake must yield back to the platform event loop.\n'
         '  void ExecuteOnePendingFunctionFromUIThread() { ExecutePendingFunctionsFromUIThread(false, true); }'),
        ('  void ExecutePendingFunctionsFromUIThread(bool is_final);',
         '  void ExecutePendingFunctionsFromUIThread(bool is_final, bool one_only = false);'),
    ),
    COMMON: (
        ('void WindowedAppContext::ExecutePendingFunctionsFromUIThread(bool is_final) {',
         'void WindowedAppContext::ExecutePendingFunctionsFromUIThread(bool is_final, bool one_only) {'),
        ('    function();\n    pending_functions_lock.lock();\n  }\n  if (is_final) {',
         '    function();\n    pending_functions_lock.lock();\n'
         '    // Each enqueue posts its own wake. Do not consume that future\n'
         '    // wake here, or a renderer faster at enqueueing than consuming\n'
         '    // can monopolize the platform event loop indefinitely.\n'
         '    if (one_only && !is_final) break;\n  }\n  if (is_final) {'),
    ),
    SDL: (
        ('  if (event.type == wakeup_event_type_) {\n    ExecutePendingFunctionsFromUIThread();\n    return;\n  }',
         '  if (event.type == wakeup_event_type_) {\n'
         '    // A perpetually nonempty custom-event queue must still pump\n'
         '    // native window messages before each bounded render callback.\n'
         '    SDL_PumpEvents();\n'
         '    if (!HasQuitFromUIThread()) ExecuteOnePendingFunctionFromUIThread();\n'
         '    return;\n  }'),
    ),
}


def patched(source, replacements):
    for old, new in replacements:
        if source.count(new) == 1:
            continue
        if source.count(old) != 1 or new in source:
            raise ValueError('UI scheduler source anchor mismatch: ' + old[:100])
        source = source.replace(old, new, 1)
    return source


def apply(root):
    # Validate all files before writing any of them.
    output = {}
    for name, replacements in PATCHES.items():
        path = root / name
        source = path.read_text(encoding='utf-8')
        output[path] = patched(source, replacements)
    for path, source in output.items():
        path.write_text(source, encoding='utf-8')


if __name__ == '__main__':
    apply(Path(sys.argv[1]))
