# scripts/tools

`mkbootimg.py` is AOSP's
`platform/system/tools/mkbootimg/mkbootimg.py` (Apache-2.0; the original
header is retained), fetched on 2026-12-11 from:

    https://android.googlesource.com/platform/system/tools/mkbootimg/+/refs/heads/main/mkbootimg.py?format=TEXT

The only local change is that the optional

    from gki.generate_gki_certificate import generate_gki_certificate

import is wrapped in `try`/`except ImportError`, so the tool runs without the
`gki/` module. We do not use GKI signing.

`scripts/pack-fork-images.sh` falls back to this file when `mkbootimg` is not
in `PATH`, which lets image packing run in Termux. Kernel builds still belong
on an x86_64 host.

## `scripts/research.py`

`scripts/research.py` is the stdlib-only research helper for this workspace.
It runs in Termux and combines:

- `local` — `rg` over `overlay/`, `docs/`, `scripts/` and the pinned
  `fork-base-src/` by default (`--all-trees` adds vendor, stock and backup
  `mainline-7.1/` trees);
- `code` — public Sourcegraph code search (works for upstream kernel files);
- `github` — GitHub repository or issue search (`--kind repos|issues`);
- `wiki` — Wikipedia search;
- `fetch` — fetch a URL and print extracted text (`--grep`, `--raw`, `--out`);
- `web` — general web search through Brave (`BRAVE_SEARCH_API_KEY`) or a
  SearXNG instance (`SEARX_URL`/`--searx`), with keyless DuckDuckGo instant
  answers + Wikipedia fallback;
- `gpu` — curated UMS9230 Mali-G57/Panfrost report from local trees and public
  Codeberg/Mesa references;
- `serve` — localhost-only browser UI (`http://127.0.0.1:8765`) for local,
  code, wiki, GitHub and web searches.

Examples:

```sh
./scripts/research.py local 'mali-valhall-jm' --tree fork-base-src
./scripts/research.py code 'arm,mali-valhall-jm'
./scripts/research.py github 'UMS9230 panfrost' --kind issues
./scripts/research.py fetch https://docs.mesa3d.org/drivers/panfrost.html \
  --grep 'G57|Valhall'
./scripts/research.py gpu
./scripts/research.py serve
```

`--save` writes command output under `work/research/` (git-ignored).  General
web search engines actively block unauthenticated scraping, so `web` does not
pretend Bing/DuckDuckGo HTML results work; configure a provider for full web
results, and use `code`/`local`/`fetch` for kernel research.
