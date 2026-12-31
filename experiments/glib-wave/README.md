# GLib wave: de-risking experiments (2026-12-31)

Results of five experiments run on a NextBSD amd64 build machine before the
GLib wave (removing GLib, GObject, libsoup and D-Bus from the engine) was
planned in detail. They are inputs for the epic's tickets, not code to merge:
this branch is never meant to become a pull request.

| Folder | Experiment | Plan stories it informs |
|---|---|---|
| E1 | GLib-off compile ledger: which files fail with USE_GLIB off, and why | G0.4, G0.5, G0.6, G5.5 |
| E2 | WebKit's curl network stack under WPE, GLib still on (draft runtime recipe, preset and WebKit fixes) | G3.1, G3.2, G3.3 |
| E3 | Event loop, IPC and process launching without GLib (kqueue/epoll pump prototype in `proto/`) | G1.1–G1.4, G2.1–G2.5 |
| E4 | WK* C API beside the GObject API (symbol-map patch, `webkit_web_view_get_wk_page()` bridge, C test) | G6.1–G6.3 |
| E5 | Frame and input handoff without WPEPlatform (option 2): first gnustep files and shared edits | G4.1–G4.6, G4.10 |

Each folder has `result.md` (what was tried, exact commands, numbers and what
it changes in the plan) and `result.json`. Large raw build logs were left out.

## Base the patches apply to

WebKit at the pin in `sources.lock` (c0c58400b7) with this repository's
`patches/` 0001–0027 applied (the libav work; WebKit commit ed099f18f9 in the
build tree). The `.patch` files are `git diff` output from that tree, relative
to the WebKit source root unless the file says otherwise. `e2-runtime-curl.patch`
applies to webkit-runtime; `e2-engine-*.patch` to this repository.

Paths such as `/build/wave/<name>` in the results are ZFS clones on the build
machine; they are not needed to use these files.
