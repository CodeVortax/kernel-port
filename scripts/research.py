#!/usr/bin/env python3
"""Small research helper for the kernel-port workspace.

The tool is deliberately stdlib-only so it works in Termux.  It combines
searching the local (partly sparse) kernel trees with a few public APIs that
work without scraping a search engine:

    local   ripgrep over overlay/, docs/, scripts/ and the pinned fork
    code    Sourcegraph code search
    github  GitHub repository / issue search
    wiki    Wikipedia search
    fetch   fetch a URL and print readable text (or save it)
    web     configured Brave/SearXNG JSON search, with keyless fallbacks
    gpu     curated Mali-G57 / Panfrost research report
    serve   localhost-only browser UI for the above

Run ``scripts/research.py --help`` or ``scripts/research.py <cmd> --help``.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import html
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RESEARCH_DIR = ROOT / "work" / "research"
USER_AGENT = "kernel-port-research/1.0 (+https://github.com/CodeVortax/kernel-port)"

DEFAULT_TREES = ("overlay", "docs", "scripts", "fork-base-src")
ALL_TREES = (
    "overlay",
    "docs",
    "scripts",
    "fork-base-src",
    "mainline-7.1",
    "vendor-kernel-5.15",
    "vendor-dt-modules-5.15",
    "stock",
)
RG_EXCLUDES = (
    "!**/.git/**",
    "!*.o",
    "!*.ko",
    "!*.a",
    "!*.so",
    "!*.bin",
    "!*.img",
    "!*.zip",
    "!*.dtb",
    "!*.dtbo",
    "!*.jar",
    "!*.pyc",
    "!*.gz",
    "!*.xz",
    "!*.lz4",
)


# ---------------------------------------------------------------------------
# Shared HTTP / text helpers


class FetchError(RuntimeError):
    pass


def _decode(data: bytes, content_type: str = "") -> str:
    m = re.search(r"charset=([A-Za-z0-9._-]+)", content_type or "", re.I)
    enc = m.group(1) if m else "utf-8"
    try:
        return data.decode(enc)
    except (LookupError, UnicodeDecodeError):
        return data.decode("utf-8", "replace")


def http_get(
    url: str,
    *,
    timeout: float = 30.0,
    headers: dict | None = None,
    max_bytes: int = 4 * 1024 * 1024,
) -> tuple[int, str, str, bytes]:
    """Return (status, content_type, final_url, body)."""
    req_headers = {
        "User-Agent": USER_AGENT,
        "Accept": "text/html,application/xhtml+xml,application/json,text/plain;q=0.9,*/*;q=0.8",
        "Accept-Language": "en-US,en;q=0.9",
    }
    if headers:
        req_headers.update(headers)
    req = urllib.request.Request(url, headers=req_headers)
    last_err: Exception | None = None
    for _ in range(2):
        try:
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                data = resp.read(max_bytes + 1)
                if len(data) > max_bytes:
                    data = data[:max_bytes]
                return (
                    getattr(resp, "status", 200),
                    resp.headers.get_content_type() if resp.headers else "",
                    resp.geturl(),
                    data,
                )
        except urllib.error.HTTPError as exc:
            last_err = exc
            if exc.code in (429, 500, 502, 503, 504):
                continue
            break
        except Exception as exc:  # URLError, timeout, TLS, ...
            last_err = exc
            continue
    raise FetchError(str(last_err) if last_err else "request failed")


def http_json(url: str, **kwargs) -> object:
    _, ctype, _, data = http_get(url, **kwargs)
    text = _decode(data, ctype)
    try:
        return json.loads(text)
    except json.JSONDecodeError as exc:
        raise FetchError(f"expected JSON from {url}: {exc}") from exc


class _HTMLText(HTMLParser):
    block_tags = {
        "address", "article", "aside", "blockquote", "br", "dd", "div", "dl",
        "dt", "fieldset", "figcaption", "figure", "footer", "form", "h1",
        "h2", "h3", "h4", "h5", "h6", "header", "hr", "li", "main", "nav",
        "ol", "p", "pre", "section", "table", "td", "th", "tr", "ul",
    }
    skip_tags = {
        "script", "style", "noscript", "svg", "canvas", "template", "iframe",
        "object", "embed", "nav", "footer", "header", "form", "button",
    }

    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.parts: list[str] = []
        self.skip = 0
        self.links: list[tuple[str, str]] = []
        self._link_href: str | None = None
        self._link_text: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        tag = tag.lower()
        if tag in self.skip_tags:
            self.skip += 1
            return
        if tag == "a":
            href = dict(attrs).get("href")
            if href:
                self._link_href = href
                self._link_text = []
        if tag in self.block_tags:
            self.parts.append("\n")
        if tag in ("td", "th"):
            self.parts.append(" ")

    def handle_endtag(self, tag: str) -> None:
        tag = tag.lower()
        if tag in self.skip_tags and self.skip:
            self.skip -= 1
            return
        if tag == "a" and self._link_href:
            text = re.sub(r"\s+", " ", "".join(self._link_text)).strip()
            self.links.append((self._link_href, text))
            self._link_href = None
            self._link_text = []
        if tag in self.block_tags:
            self.parts.append("\n")
        if tag in ("td", "th"):
            self.parts.append(" ")

    def handle_data(self, data: str) -> None:
        if self.skip:
            return
        self.parts.append(data)
        if self._link_href:
            self._link_text.append(data)


def html_to_text(markup: str) -> tuple[str, list[tuple[str, str]]]:
    parser = _HTMLText()
    parser.feed(markup)
    parser.close()
    lines: list[str] = []
    for raw in "".join(parser.parts).splitlines():
        line = re.sub(r"[ \t\r\f\v]+", " ", raw).strip()
        if line:
            lines.append(line)
    return "\n".join(lines), parser.links


def extract_text(content_type: str, data: bytes) -> tuple[str, list[tuple[str, str]]]:
    text = _decode(data, content_type)
    low = content_type.lower()
    if "html" in low or re.match(r"\s*(?:<!doctype\s+html|<html\b)", text, re.I):
        return html_to_text(text)
    return text, []


def slugify(text: str, limit: int = 40) -> str:
    slug = re.sub(r"[^A-Za-z0-9._-]+", "-", text.strip()).strip("-")
    return (slug or "result")[:limit]


def save_report(title: str, body: str) -> Path:
    RESEARCH_DIR.mkdir(parents=True, exist_ok=True)
    stamp = _dt.datetime.now(_dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    path = RESEARCH_DIR / f"{stamp}-{slugify(title)}.md"
    path.write_text(body, encoding="utf-8")
    return path


def print_or_save(text: str, title: str, save: bool) -> None:
    print(text)
    if save:
        path = save_report(title, text + "\n")
        print(f"\n[saved] {path.relative_to(ROOT)}")


def rel(path: Path) -> str:
    try:
        return str(path.resolve().relative_to(ROOT))
    except ValueError:
        return str(path)


# ---------------------------------------------------------------------------
# Local search


def local_search(
    query: str,
    trees: list[str] | tuple[str, ...] = DEFAULT_TREES,
    *,
    globs: list[str] | None = None,
    max_lines: int = 80,
    context: int = 0,
    files_only: bool = False,
    literal: bool = False,
    timeout: float = 120.0,
) -> str:
    rg = shutil.which("rg")
    if not rg:
        raise RuntimeError("ripgrep (rg) not found in PATH")
    paths: list[str] = []
    for tree in trees:
        candidate = Path(tree)
        if not candidate.is_absolute():
            candidate = ROOT / candidate
        if candidate.exists():
            paths.append(str(candidate))
    if not paths:
        raise RuntimeError(f"none of the requested trees exist: {', '.join(trees)}")

    args = [
        rg,
        "--line-number",
        "--no-heading",
        "--color=never",
        "--smart-case",
        "--no-messages",
        "--max-filesize",
        "8M",
        "--max-count",
        "50",
    ]
    if literal:
        args.append("--fixed-strings")
    if files_only:
        args.append("--files-with-matches")
    if context:
        args.extend(["--context", str(context)])
    for pattern in RG_EXCLUDES:
        args.extend(["--glob", pattern])
    for pattern in globs or []:
        args.extend(["--glob", pattern])
    args.extend(["-e", query, *paths])
    try:
        proc = subprocess.run(
            args,
            capture_output=True,
            text=True,
            errors="replace",
            timeout=timeout,
            cwd=ROOT,
        )
    except subprocess.TimeoutExpired as exc:
        raise RuntimeError(f"rg timed out after {timeout:g}s") from exc
    lines = proc.stdout.splitlines()
    total = len(lines)
    shown = lines[:max_lines]
    out = "\n".join(shown).replace(str(ROOT) + "/", "")
    if not out:
        if proc.returncode not in (0, 1):
            err = (proc.stderr or "").strip()
            return f"no matches (rg exit {proc.returncode}{': ' + err if err else ''})"
        return "no matches"
    if total > len(shown):
        out += f"\n... {total - len(shown)} more line(s); raise --max to see them"
    return out


# ---------------------------------------------------------------------------
# Sourcegraph code search (public stream API)


def sourcegraph_search(
    query: str,
    *,
    repo: str | None = None,
    lang: str | None = None,
    pattern_type: str = "literal",
    max_results: int = 40,
    timeout: float = 60.0,
) -> str:
    parts = [
        "context:global",
        "fork:yes",
        "archived:yes",
        f"patterntype:{pattern_type}",
        f"count:{max(max_results * 2, 20)}",
    ]
    if repo:
        parts.append(f"repo:{repo}")
    if lang:
        parts.append(f"lang:{lang}")
    # NB: Sourcegraph's stream API treats quoted literals as a phrase and
    # returns zero matches for a single quoted term; pass the literal raw.
    parts.append(query)
    url = "https://sourcegraph.com/.api/search/stream?" + urllib.parse.urlencode({"q": " ".join(parts)})
    try:
        _, ctype, _, data = http_get(
            url,
            timeout=timeout,
            headers={"Accept": "text/event-stream"},
            max_bytes=16 * 1024 * 1024,
        )
    except FetchError as exc:
        return f"sourcegraph error: {exc}"
    text = _decode(data, ctype).replace("\r\n", "\n")
    rows: list[str] = []
    for block in text.split("\n\n"):
        event = None
        data_lines: list[str] = []
        for line in block.splitlines():
            if line.startswith("event:"):
                event = line[6:].strip()
            elif line.startswith("data:"):
                data_lines.append(line[5:].lstrip())
        if event != "matches" or not data_lines:
            continue
        try:
            payload = json.loads("\n".join(data_lines))
        except json.JSONDecodeError:
            continue
        if not isinstance(payload, list):
            continue
        for match in payload:
            if not isinstance(match, dict):
                continue
            repository = match.get("repository", "")
            path = match.get("path", "")
            for lm in match.get("lineMatches", []) or []:
                line_no = int(lm.get("lineNumber", 0)) + 1
                line = lm.get("line", "")
                line = html.unescape(re.sub(r"<[^>]+>", "", line)).strip()
                rows.append(f"{repository}/{path}:{line_no}: {line}")
                if len(rows) >= max_results:
                    break
            if len(rows) >= max_results:
                break
        if len(rows) >= max_results:
            break
    if not rows:
        return "no matches"
    if len(rows) == max_results:
        rows.append(f"... limited to {max_results} result(s)")
    return "\n".join(rows)


# ---------------------------------------------------------------------------
# GitHub / Wikipedia / fetch


def github_search(kind: str, query: str, limit: int = 8) -> str:
    endpoint = "repositories" if kind == "repos" else "issues"
    params = urllib.parse.urlencode({"q": query, "per_page": str(limit)})
    headers = {
        "Accept": "application/vnd.github+json",
        "X-GitHub-Api-Version": "2022-11-28",
    }
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"
    try:
        data = http_json(f"https://api.github.com/search/{endpoint}?{params}", headers=headers, timeout=30)
    except FetchError as exc:
        return f"github error: {exc}"
    if not isinstance(data, dict):
        return "github error: unexpected response"
    items = data.get("items") or []
    if not items:
        return "no matches"
    rows = [f"{data.get('total_count', len(items))} result(s); showing {len(items)}"]
    if kind == "repos":
        for item in items:
            stars = item.get("stargazers_count", "?")
            desc = (item.get("description") or "").replace("\n", " ")
            rows.append(
                f"- {item.get('full_name')}  ★{stars}  {item.get('html_url')}\n"
                f"  {desc[:160]}"
            )
    else:
        for item in items:
            rows.append(
                f"- [{item.get('state', '?')}] {item.get('title')}  {item.get('html_url')}"
            )
    return "\n".join(rows)


def wiki_search(query: str, *, lang: str = "en", limit: int = 8) -> str:
    params = urllib.parse.urlencode(
        {
            "action": "query",
            "list": "search",
            "srsearch": query,
            "srlimit": str(limit),
            "srprop": "snippet",
            "format": "json",
            "utf8": "1",
        }
    )
    url = f"https://{lang}.wikipedia.org/w/api.php?{params}"
    try:
        data = http_json(url, timeout=30)
    except FetchError as exc:
        return f"wikipedia error: {exc}"
    if not isinstance(data, dict):
        return "wikipedia error: unexpected response"
    results = data.get("query", {}).get("search", [])
    if not results:
        return "no matches"
    rows: list[str] = []
    for item in results:
        title = item.get("title", "")
        snippet = html.unescape(re.sub(r"<[^>]+>", "", item.get("snippet", "")))
        snippet = re.sub(r"\s+", " ", snippet).strip()
        page = f"https://{lang}.wikipedia.org/wiki/{urllib.parse.quote(title.replace(' ', '_'))}"
        rows.append(f"- {title}\n  {page}\n  {snippet}")
    return "\n".join(rows)


def fetch_url(
    url: str,
    *,
    max_chars: int = 12000,
    grep: str | None = None,
    raw: bool = False,
    out: str | None = None,
) -> str:
    try:
        _, ctype, final_url, data = http_get(url, timeout=45, max_bytes=8 * 1024 * 1024)
    except FetchError as exc:
        return f"fetch error: {exc}"
    if out:
        target = Path(out)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    text, links = extract_text(ctype, data)
    if grep:
        try:
            rx = re.compile(grep, re.I | re.M)
        except re.error as exc:
            return f"bad --grep regex: {exc}"
        text = "\n".join(line for line in text.splitlines() if rx.search(line))
    if raw:
        display = _decode(data, ctype)
    else:
        display = text
    if len(display) > max_chars:
        display = display[:max_chars] + f"\n... [{len(display) - max_chars} more chars; use --max or --out]"
    header = f"URL: {final_url}\nType: {ctype}\nBytes: {len(data)}"
    if out:
        header += f"\nSaved: {out}"
    if links and not raw:
        header += f"\nLinks found: {len(links)} (use --raw to see HTML)"
    return header + "\n\n" + display


# ---------------------------------------------------------------------------
# Web search (configured providers; keyless fallbacks)


def _brave_search(query: str, limit: int) -> list[dict]:
    key = os.environ.get("BRAVE_SEARCH_API_KEY")
    if not key:
        raise FetchError("BRAVE_SEARCH_API_KEY is not set")
    params = urllib.parse.urlencode({"q": query, "count": str(limit)})
    data = http_json(
        f"https://api.search.brave.com/res/v1/web/search?{params}",
        headers={"X-Subscription-Token": key, "Accept": "application/json"},
    )
    out = []
    if isinstance(data, dict):
        for item in (data.get("web") or {}).get("results", [])[:limit]:
            out.append(
                {
                    "title": item.get("title", ""),
                    "url": item.get("url", ""),
                    "snippet": item.get("description", ""),
                }
            )
    return out


def _searx_search(query: str, limit: int, base: str) -> list[dict]:
    base = base.rstrip("/")
    params = urllib.parse.urlencode({"q": query, "format": "json"})
    data = http_json(f"{base}/search?{params}", headers={"Accept": "application/json"})
    out = []
    if isinstance(data, dict):
        for item in (data.get("results") or [])[:limit]:
            out.append(
                {
                    "title": item.get("title", ""),
                    "url": item.get("url", ""),
                    "snippet": item.get("content", ""),
                }
            )
    return out


def _ddg_instant(query: str, limit: int) -> list[dict]:
    params = urllib.parse.urlencode(
        {"q": query, "format": "json", "no_html": "1", "skip_disambig": "1"}
    )
    data = http_json("https://api.duckduckgo.com/?" + params)
    out: list[dict] = []
    if not isinstance(data, dict):
        return out
    if data.get("AbstractText"):
        out.append(
            {
                "title": data.get("Heading") or query,
                "url": data.get("AbstractURL", ""),
                "snippet": data.get("AbstractText", ""),
            }
        )
    if data.get("Answer"):
        out.append({"title": "Instant answer", "url": data.get("AbstractURL", ""), "snippet": data.get("Answer", "")})
    for topic in data.get("RelatedTopics") or []:
        if len(out) >= limit:
            break
        if isinstance(topic, dict) and topic.get("Text"):
            out.append(
                {
                    "title": topic.get("Text", "").split(" - ", 1)[0],
                    "url": topic.get("FirstURL", ""),
                    "snippet": topic.get("Text", ""),
                }
            )
    return out[:limit]


def web_search(query: str, *, provider: str = "auto", limit: int = 8, searx_url: str | None = None) -> str:
    providers = [provider]
    if provider == "auto":
        providers = []
        if os.environ.get("BRAVE_SEARCH_API_KEY"):
            providers.append("brave")
        if searx_url or os.environ.get("SEARX_URL"):
            providers.append("searx")
        providers.extend(["ddg", "wiki"])

    rows: list[str] = []
    used: list[str] = []
    notes: list[str] = []
    for name in providers:
        items: list[dict] = []
        try:
            if name == "brave":
                items = _brave_search(query, limit)
            elif name == "searx":
                base = searx_url or os.environ.get("SEARX_URL")
                if not base:
                    notes.append("searx skipped: set SEARX_URL or pass --searx")
                    continue
                items = _searx_search(query, limit, base)
            elif name == "ddg":
                items = _ddg_instant(query, limit)
            elif name == "wiki":
                wiki_text = wiki_search(query, limit=min(limit, 5))
                if wiki_text != "no matches":
                    rows.append("## Wikipedia\n" + wiki_text)
                    used.append("wikipedia")
                continue
            else:
                notes.append(f"unknown provider: {name}")
                continue
        except FetchError as exc:
            notes.append(f"{name} failed: {exc}")
            continue
        if name in ("brave", "searx") and not items:
            notes.append(f"{name}: no results")
            continue
        if items:
            used.append(name)
            rows.append(f"## {name}")
            for item in items:
                title = item.get("title", "").strip()
                url = item.get("url", "").strip()
                snippet = re.sub(r"\s+", " ", item.get("snippet", "")).strip()
                rows.append(f"- {title}\n  {url}\n  {snippet[:240]}")
        elif name == "ddg":
            notes.append("duckduckgo instant answer: no result")
    if not rows:
        rows.append("no results")
    if notes:
        rows.append("## notes\n" + "\n".join(f"- {n}" for n in notes))
    if provider == "auto" and "brave" not in used and "searx" not in used:
        rows.append(
            "## tip\n"
            "For full web results configure BRAVE_SEARCH_API_KEY or SEARX_URL; "
            "without them this command falls back to DuckDuckGo instant answers and Wikipedia.\n"
            "For code and kernel sources use `code`, `github`, `local` and `fetch`."
        )
    return "\n".join(rows)


# ---------------------------------------------------------------------------
# Curated GPU research report


def _read_repo_file(repo_dir: str, path: str) -> str:
    full = ROOT / repo_dir / path
    if full.exists():
        return full.read_text(encoding="utf-8", errors="replace")
    try:
        proc = subprocess.run(
            ["git", "-C", str(ROOT / repo_dir), "show", f"HEAD:{path}"],
            capture_output=True,
            text=True,
            errors="replace",
            timeout=30,
        )
        if proc.returncode == 0:
            return proc.stdout
    except (OSError, subprocess.TimeoutExpired):
        pass
    return ""


def _extract_block(text: str, needle: str, *, before: int = 3, after: int = 24) -> str:
    lines = text.splitlines()
    for i, line in enumerate(lines):
        if needle in line:
            start = max(0, i - before)
            end = min(len(lines), i + after)
            return "\n".join(lines[start:end])
    return ""


def gpu_report() -> str:
    """Return a reproducible Markdown report for the UMS9230 Mali-G57 port."""
    sections: list[str] = []
    now = _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
    sections.append(
        "# UMS9230 Mali-G57 / Panfrost research report\n\n"
        f"Generated: {now}\n\n"
        "Sources: local pinned fork + overlay + stock DT + public Codeberg/Mesa docs.\n"
        "Remote fetches are live; if Codeberg is unavailable the local evidence below still applies."
    )

    # Local pinned fork
    dtsi = _read_repo_file("fork-base-src", "arch/arm64/boot/dts/sprd/ums9230.dtsi")
    gpu_node = _extract_block(dtsi, "gpu: gpu@23100000", before=1, after=18)
    binding = _read_repo_file(
        "fork-base-src", "Documentation/devicetree/bindings/gpu/arm,mali-bifrost.yaml"
    )
    binding_line = next((ln.strip() for ln in binding.splitlines() if "sprd,ums9230-mali" in ln), "")
    drv = _read_repo_file("fork-base-src", "drivers/gpu/drm/panfrost/panfrost_drv.c")
    drv_line = next((ln.strip() for ln in drv.splitlines() if "sprd,ums9230-mali" in ln), "")
    pm = _read_repo_file("fork-base-src", "drivers/pmdomain/sprd/ums9230-pm-domains.h")
    pm_block = _extract_block(pm, "UMS9230_POWER_DOMAIN_GPU_TOP", before=1, after=6)
    local = [
        "## Local pinned fork (`fork-base-src` @ HEAD)",
        "",
        "### GPU DT node in `ums9230.dtsi`",
        "```dts\n" + (gpu_node or "GPU node not found") + "\n```",
        "",
        "### Binding and driver support",
        f"- `arm,mali-bifrost.yaml`: `{binding_line or 'sprd,ums9230-mali not found'}`",
        f"- `panfrost_drv.c`: `{drv_line or 'sprd,ums9230-mali match not found'}`",
        "- Panfrost `dt_match` supports both `arm,mali-valhall-jm` and the SoC-specific `sprd,ums9230-mali` (mapped to `default_pm_rt_data`).",
        "",
        "### SoC power domain",
        "```c\n" + (pm_block or "GPU power-domain data not found") + "\n```",
    ]
    sections.append("\n".join(local))

    # Overlay status
    overlay_dts = _read_repo_file("overlay", "arch/arm64/boot/dts/sprd/ums9230-hulk.dts")
    overlay_frag = _read_repo_file("overlay", "arch/arm64/configs/ums9230-hulk.fragment")
    has_gpu_enable = bool(re.search(r"&gpu\s*\{", overlay_dts))
    has_panfrost_cfg = bool(re.search(r"^CONFIG_DRM_PANFROST=", overlay_frag, re.M))
    sections.append(
        "## Overlay status\n\n"
        f"- Hulk board DTS enables `&gpu`: **{'yes' if has_gpu_enable else 'no'}**\n"
        f"- Hulk fragment sets `CONFIG_DRM_PANFROST`: **{'yes' if has_panfrost_cfg else 'no'}**\n"
        "- Therefore the pinned fork contains the GPU node and Panfrost support, but the C51 overlay does not enable the GPU yet."
    )

    # Stock C51
    stock = _read_repo_file("stock", "vendor_boot/board.dts")
    stock_gpu = _extract_block(stock, "gpu: gpu@23100000", before=1, after=27)
    sections.append(
        "## C51 stock DT (`stock/vendor_boot/board.dts`)\n\n"
        "```dts\n" + (stock_gpu or "GPU node not found") + "\n```\n\n"
        "Stock uses `sprd,mali-natt` + `gpu-supply`, vendor DVFS syscons, an OPP table "
        "at 384/512/614.4/768/850 MHz, `gpu_bin` eFuse bits, and IRQ names `JOB/MMU/GPU`. "
        "Mainline Panfrost expects `mali-supply`, `clocks`, `power-domains` and lower-case "
        "`job/mmu/gpu` names; the fork's `ums9230.dtsi` node already supplies those."
    )

    # Remote Codeberg fork
    remote_lines: list[str] = []
    try:
        _, ctype, _, data = http_get(
            "https://codeberg.org/api/v1/repos/ums9230-mainline/linux/raw/"
            "arch/arm64/boot/dts/sprd/ums9230.dtsi?ref=ums9230",
            timeout=30,
        )
        remote_dtsi = _decode(data, ctype)
        remote_gpu = _extract_block(remote_dtsi, "gpu: gpu@23100000", before=1, after=18)
        remote_lines.append(
            "### Codeberg `ums9230-mainline/linux` `ums9230.dtsi`\n"
            "```dts\n" + (remote_gpu or "GPU node not found") + "\n```"
        )
        _, ctype, _, data = http_get(
            "https://codeberg.org/api/v1/repos/ums9230-mainline/linux/raw/"
            "arch/arm64/boot/dts/sprd/ums9230-reeder-s19mps.dts?ref=ums9230",
            timeout=30,
        )
        board = _decode(data, ctype)
        board_gpu = _extract_block(board, "&gpu {", before=0, after=6)
        remote_lines.append(
            "### Codeberg Reeder S19 Max Pro S board enable\n"
            "```dts\n" + (board_gpu or "&gpu block not found") + "\n```"
        )
    except FetchError as exc:
        remote_lines.append(f"Codeberg fetch failed: {exc}")
    remote_lines.append(
        "- Upstream port work: https://codeberg.org/ums9230-mainline/linux (branch `ums9230`)\n"
        "- Binding commit: https://codeberg.org/ums9230-mainline/linux/commit/"
        "3c5123b3d38745495414621f9a60ad5d24933a42\n"
        "- FOSDEM 2026 talk, \"Running Mainline Linux on the Jolla C2\" (same UMS9230/T606 SoC): "
        "https://fosdem.org/2026/events/attachments/9KYVGM-jolla-c2/slides/267073/c2_egt5x46.pdf\n"
        "- Mesa Panfrost driver documentation: https://docs.mesa3d.org/drivers/panfrost.html"
    )
    sections.append("## Public upstream/port references\n\n" + "\n".join(remote_lines))

    # Mesa docs evidence (best effort)
    try:
        _, ctype, _, data = http_get("https://docs.mesa3d.org/drivers/panfrost.html", timeout=30)
        mesa_text, _ = extract_text(ctype, data)
        hits = [ln for ln in mesa_text.splitlines() if "G57" in ln or "Valhall" in ln]
        if hits:
            sections.append(
                "## Mesa Panfrost support evidence\n\n"
                + "\n".join(f"- {h[:300]}" for h in hits[:6])
            )
    except FetchError as exc:
        sections.append(f"## Mesa Panfrost support evidence\n\nMesa docs fetch failed: {exc}")

    sections.append(
        "## Suggested next steps (not yet applied)\n\n"
        "1. Enable `CONFIG_DRM_PANFROST=y` (and `CONFIG_SPRD_PM_DOMAINS=y`) in the C51 fragment.\n"
        "2. Add an `&gpu { mali-supply = <&vddgpu>; status = \"okay\"; };` node to the Hulk board DTS on a test branch.\n"
        "3. Keep GPU off in the first-boot fallback; boot a test image and read the Panfrost probe/GPU_ID line to close Q33.\n"
        "4. Decide whether the stock 384–850 MHz OPP table belongs in a mainline `operating-points-v2` table; Panfrost devfreq can use it, but regulator voltage scaling needs the `vddgpu` regulator to support the requested ranges.\n"
        "5. Treat `system-coherency = <31>`, vendor DVFS syscons and `gpu_bin` as vendor-specific; do not copy them into the mainline node without driver support."
    )
    return "\n\n".join(sections)


# ---------------------------------------------------------------------------
# Localhost browser UI


INDEX_HTML = """<!doctype html>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>kernel-port research</title>
<style>
  body { font: 15px/1.45 system-ui, sans-serif; margin: 1.2rem auto; max-width: 86rem; padding: 0 1rem; color: #ddd; background: #111; }
  h1 { font-size: 1.25rem; margin: 0 0 .8rem; }
  form { display: grid; gap: .55rem; padding: .9rem; border: 1px solid #333; border-radius: 8px; background: #181818; }
  input[type=text] { width: 100%; box-sizing: border-box; padding: .55rem; background: #0b0b0b; color: #eee; border: 1px solid #444; border-radius: 5px; }
  .row { display: flex; flex-wrap: wrap; gap: .8rem; align-items: center; }
  label { white-space: nowrap; }
  button { padding: .45rem .9rem; cursor: pointer; }
  pre { white-space: pre-wrap; word-break: break-word; margin-top: 1rem; padding: .9rem; border: 1px solid #333; border-radius: 8px; background: #0b0b0b; min-height: 4rem; }
  small { color: #999; }
</style>
<h1>kernel-port research</h1>
<form id="form">
  <input id="q" type="text" placeholder="query, e.g. mali-valhall-jm or sprd,ums9230-mali" autofocus>
  <div class="row">
    <label><input type="checkbox" name="scope" value="local" checked> local</label>
    <label><input type="checkbox" name="scope" value="code" checked> code (Sourcegraph)</label>
    <label><input type="checkbox" name="scope" value="wiki"> wiki</label>
    <label><input type="checkbox" name="scope" value="github"> github repos</label>
    <label><input type="checkbox" name="scope" value="web"> web</label>
    <button type="submit">Search</button>
  </div>
  <small>Local searches cover overlay/, docs/, scripts/ and the pinned fork. Web uses configured Brave/SearXNG or keyless fallbacks.</small>
</form>
<pre id="out">Ready.</pre>
<script>
const form = document.getElementById('form');
const out = document.getElementById('out');
form.addEventListener('submit', async (event) => {
  event.preventDefault();
  const q = document.getElementById('q').value.trim();
  if (!q) return;
  const scopes = [...form.querySelectorAll('input[name=scope]:checked')].map(x => x.value).join(',');
  out.textContent = 'Searching...';
  try {
    const res = await fetch('/api/search?' + new URLSearchParams({q, scope: scopes}));
    out.textContent = await res.text();
  } catch (err) {
    out.textContent = 'Error: ' + err;
  }
});
</script>
"""


def serve_ui(host: str, port: int) -> None:
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt: str, *args) -> None:
            sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))

        def _send(self, status: int, body: str, ctype: str = "text/plain; charset=utf-8") -> None:
            data = body.encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self) -> None:  # noqa: N802 (http.server API)
            parsed = urllib.parse.urlparse(self.path)
            if parsed.path in ("/", "/index.html"):
                self._send(200, INDEX_HTML, "text/html; charset=utf-8")
                return
            if parsed.path == "/api/search":
                qs = urllib.parse.parse_qs(parsed.query)
                query = (qs.get("q") or [""])[0].strip()
                scopes = [s for s in ((qs.get("scope") or ["local,code"])[0]).split(",") if s]
                if not query:
                    self._send(400, "missing q")
                    return
                chunks: list[str] = []
                for scope in scopes:
                    try:
                        if scope == "local":
                            body = local_search(query, DEFAULT_TREES, max_lines=60)
                        elif scope == "code":
                            body = sourcegraph_search(query, max_results=30)
                        elif scope == "wiki":
                            body = wiki_search(query)
                        elif scope == "github":
                            body = github_search("repos", query)
                        elif scope == "web":
                            body = web_search(query)
                        else:
                            body = f"unknown scope: {scope}"
                    except Exception as exc:  # keep the UI alive
                        body = f"error: {exc}"
                    chunks.append(f"===== {scope} =====\n{body}")
                self._send(200, "\n\n".join(chunks))
                return
            self._send(404, "not found")

    server = ThreadingHTTPServer((host, port), Handler)
    print(f"serving research UI on http://{host}:{port} (Ctrl-C to stop)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")
    finally:
        server.server_close()


# ---------------------------------------------------------------------------
# CLI


def _add_save(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--save", action="store_true", help="also save the output under work/research/")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Local + public-API research helper for kernel-port",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=(
            "examples:\n"
            "  scripts/research.py local 'mali-valhall-jm' --tree fork-base-src\n"
            "  scripts/research.py code 'sprd,ums9230-mali' --save\n"
            "  scripts/research.py github 'UMS9230 panfrost' --kind issues\n"
            "  scripts/research.py wiki 'Mali-G57'\n"
            "  scripts/research.py fetch https://docs.mesa3d.org/drivers/panfrost.html --grep 'G57|Valhall'\n"
            "  scripts/research.py gpu\n"
            "  scripts/research.py serve\n"
        ),
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("local", help="ripgrep local trees")
    p.add_argument("query", nargs="+")
    p.add_argument("--tree", action="append", help="tree/path to search (repeatable; default: overlay docs scripts fork-base-src)")
    p.add_argument("--all-trees", action="store_true", help="include vendor, stock and backup mainline trees")
    p.add_argument("--glob", action="append", default=[], help="extra rg glob (repeatable)")
    p.add_argument("--max", type=int, default=80, help="maximum output lines (default 80)")
    p.add_argument("--context", type=int, default=0, help="rg context lines")
    p.add_argument("--files", action="store_true", help="list matching files only")
    p.add_argument("--literal", action="store_true", help="fixed-string search")
    _add_save(p)
    p.set_defaults(func=cmd_local)

    p = sub.add_parser("code", help="search public code with Sourcegraph")
    p.add_argument("query", nargs="+")
    p.add_argument("--repo", help="restrict with Sourcegraph repo: pattern")
    p.add_argument("--lang", help="restrict with Sourcegraph lang:")
    p.add_argument("--regex", action="store_true", help="treat query as regexp instead of literal")
    p.add_argument("--max", type=int, default=40)
    _add_save(p)
    p.set_defaults(func=cmd_code)

    p = sub.add_parser("github", help="search GitHub repositories or issues")
    p.add_argument("query", nargs="+")
    p.add_argument("--kind", choices=("repos", "issues"), default="repos")
    p.add_argument("--max", type=int, default=8)
    _add_save(p)
    p.set_defaults(func=cmd_github)

    p = sub.add_parser("wiki", help="search Wikipedia")
    p.add_argument("query", nargs="+")
    p.add_argument("--lang", default="en")
    p.add_argument("--max", type=int, default=8)
    _add_save(p)
    p.set_defaults(func=cmd_wiki)

    p = sub.add_parser("fetch", help="fetch a URL and print readable text")
    p.add_argument("url")
    p.add_argument("--max", type=int, default=12000, help="maximum characters to print")
    p.add_argument("--grep", help="only print lines matching this regex")
    p.add_argument("--raw", action="store_true", help="print raw bytes as text instead of extracted text")
    p.add_argument("--out", help="save the raw response body to this file")
    _add_save(p)
    p.set_defaults(func=cmd_fetch)

    p = sub.add_parser("web", help="web search via Brave/SearXNG or keyless fallbacks")
    p.add_argument("query", nargs="+")
    p.add_argument("--provider", choices=("auto", "brave", "searx", "ddg", "wiki"), default="auto")
    p.add_argument("--searx", help="SearXNG base URL (default: $SEARX_URL)")
    p.add_argument("--max", type=int, default=8)
    _add_save(p)
    p.set_defaults(func=cmd_web)

    p = sub.add_parser("gpu", help="curated UMS9230 Mali-G57 / Panfrost report")
    p.add_argument("--out", help="write report to this file")
    p.set_defaults(func=cmd_gpu)

    p = sub.add_parser("serve", help="start a localhost-only browser search UI")
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=8765)
    p.set_defaults(func=cmd_serve)

    return parser


def cmd_local(args: argparse.Namespace) -> None:
    trees = ALL_TREES if args.all_trees else (args.tree or list(DEFAULT_TREES))
    text = local_search(
        " ".join(args.query),
        trees,
        globs=args.glob,
        max_lines=args.max,
        context=args.context,
        files_only=args.files,
        literal=args.literal,
    )
    print_or_save(text, "local-" + " ".join(args.query), args.save)


def cmd_code(args: argparse.Namespace) -> None:
    text = sourcegraph_search(
        " ".join(args.query),
        repo=args.repo,
        lang=args.lang,
        pattern_type="regexp" if args.regex else "literal",
        max_results=args.max,
    )
    print_or_save(text, "code-" + " ".join(args.query), args.save)


def cmd_github(args: argparse.Namespace) -> None:
    text = github_search(args.kind, " ".join(args.query), limit=args.max)
    print_or_save(text, f"github-{args.kind}-" + " ".join(args.query), args.save)


def cmd_wiki(args: argparse.Namespace) -> None:
    text = wiki_search(" ".join(args.query), lang=args.lang, limit=args.max)
    print_or_save(text, "wiki-" + " ".join(args.query), args.save)


def cmd_fetch(args: argparse.Namespace) -> None:
    text = fetch_url(args.url, max_chars=args.max, grep=args.grep, raw=args.raw, out=args.out)
    print_or_save(text, "fetch-" + urllib.parse.urlparse(args.url).netloc, args.save)


def cmd_web(args: argparse.Namespace) -> None:
    text = web_search(
        " ".join(args.query),
        provider=args.provider,
        limit=args.max,
        searx_url=args.searx,
    )
    print_or_save(text, "web-" + " ".join(args.query), args.save)


def cmd_gpu(args: argparse.Namespace) -> None:
    text = gpu_report()
    if args.out:
        out = Path(args.out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text + "\n", encoding="utf-8")
        print(f"[saved] {out}")
    else:
        print(text)


def cmd_serve(args: argparse.Namespace) -> None:
    serve_ui(args.host, args.port)


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        args.func(args)
    except KeyboardInterrupt:
        return 130
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
