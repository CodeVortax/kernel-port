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
