#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""What's new, for the site (tools/make_pages.py): the release notes as they are on GitHub, so they are written once.

  latest(releases, version)   the installers' section: this version's notes
  page(releases)              the changes/ page: every version's, the newest open, the others folded

releases() reads the published releases with the GitHub command line (gh), or from the JSON file CHANGELOG_JSON names
(the same list, for a build without a network). The notes' Markdown is the little they use: headings, lists, quotes,
bold, code and links; #123 and @name link to GitHub. Anything else is shown as written; no HTML gets through."""
import html
import json
import os
import re
import subprocess
from datetime import date

INLINE = re.compile(r"`(?P<code>[^`]+)`"
                    r"|\*\*(?P<bold>.+?)\*\*"
                    r"|\[(?P<text>[^\]]+)\]\((?P<href>https?://[^)\s]+)\)"
                    r"|(?P<url>https?://[^\s<>]*[^\s<>.,;:!?)\"'])"
                    r"|(?<![\w&/#])#(?P<issue>\d+)\b"
                    r"|(?<![\w/@.])@(?P<user>[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?)")


def releases(repo):
    """the published releases, newest first: [{"version", "date", "body"}]; repo: https://github.com/OWNER/NAME"""
    src = os.environ.get("CHANGELOG_JSON")
    if src:
        with open(src, encoding="utf-8") as f:
            raw = json.load(f)
    else:
        path = "repos/" + repo.removeprefix("https://github.com/") + "/releases?per_page=100"
        try:
            r = subprocess.run(["gh", "api", "--paginate", "--slurp", path], capture_output=True, text=True, check=True)
        except (OSError, subprocess.CalledProcessError) as e:
            raise SystemExit(f"changelog: the releases could not be read with gh: {getattr(e, 'stderr', '') or e}")
        raw = [x for part in json.loads(r.stdout) for x in part]
    out = [{"version": x["tag_name"].removeprefix("v"), "date": x["published_at"][:10], "body": x["body"] or ""}
           for x in raw if not x["draft"] and x["published_at"]]
    return sorted(out, key=lambda x: order(x["version"]), reverse=True)


def order(version):
    """0.9.3 < 0.10; a beta before its release"""
    num, _, beta = version.partition("-")
    return [int(n) for n in num.split(".")] + [0] * (3 - num.count(".") - 1), not beta


def day(iso):
    d = date.fromisoformat(iso)
    return f'<time datetime="{iso}">{d:%B} {d.day}, {d.year}</time>'


def inline(text, repo):
    def one(m):
        g = m.groupdict()
        if g["code"]:
            return f"<code>{html.escape(g['code'])}</code>"
        if g["bold"]:
            return f"<strong>{inline(g['bold'], repo)}</strong>"
        if g["issue"]:
            return f'<a href="{repo}/issues/{g["issue"]}">#{g["issue"]}</a>'
        if g["user"]:
            return f'<a href="https://github.com/{g["user"]}">@{g["user"]}</a>'
        href = g["href"] or g["url"]
        return f'<a href="{html.escape(href)}">{html.escape(g["text"] or href)}</a>'
    out, at = [], 0
    for m in INLINE.finditer(text):
        out += [html.escape(text[at:m.start()]), one(m)]
        at = m.end()
    return "".join(out) + html.escape(text[at:])


def render(body, repo, top=3):
    """the notes in HTML; their highest heading becomes h<top>"""
    out, para, items = [], [], []
    heads = [len(m) for m in re.findall(r"^(#{1,6}) ", body, re.M)]
    up = min(heads) if heads else 1

    def flush():
        if para:
            out.append("<p>" + "<br>\n".join(inline(p, repo) for p in para) + "</p>")
            para.clear()
        if items:
            out.append("<ul>\n" + "\n".join(f"<li>{inline(i, repo)}</li>" for i in items) + "\n</ul>")
            items.clear()

    for line in body.replace("\r\n", "\n").split("\n"):
        head, item = re.match(r"(#{1,6}) +(.*)", line), re.match(r"\s*[-*] +(.*)", line)
        if head:
            flush()
            n = min(6, top + len(head[1]) - up)
            out.append(f"<h{n}>{inline(head[2].strip(), repo)}</h{n}>")
        elif item:
            if para:
                flush()
            items.append(item[1].strip())
        elif not line.strip():
            flush()
        elif items and line[:1] == " ":              # (a list item's next line)
            items[-1] += " " + line.strip()
        else:
            if items:
                flush()
            para.append(re.sub(r"^> ?", "", line).strip())
    flush()
    return "\n".join(out)


def find(rel, version):
    for r in rel:
        if r["version"] == version:
            return r
    raise SystemExit(f"changelog: no published release {version} (publish it before the site)")


def line(rel, version):
    """the installers' first line"""
    return (f'<p class="which" lang="en">This installs version <strong>{html.escape(version)}</strong>, from {day(find(rel, version)["date"])}. '
            '<a href="#new">What\'s new</a></p>')


def latest(rel, version, repo):
    return (f'<section id="new" class="changes" lang="en">\n<h2>What\'s new in {html.escape(version)}</h2>\n'
            f'{render(find(rel, version)["body"], repo)}\n'
            f'<p><a href="../changes/">What was new in earlier versions</a></p>\n</section>')


def page(rel, repo, style):
    """changes/index.html"""
    one = []
    for i, r in enumerate(rel):
        v = html.escape(r["version"])
        one.append(f'<details id="v{v}"{" open" if not i else ""}>\n<summary><h2>{v}</h2> {day(r["date"])}</summary>\n'
                   f'{render(r["body"], repo)}\n</details>')
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>What's new in LOOM-8</title>
<meta name="description" content="What changed in each version of LOOM-8.">
{style}
</head>
<body>
<main>
<h1>What's new</h1>
<p>Choose a version to see what changed. To get the latest one, <a href="../install/">install LOOM-8</a>.</p>
<div class="changes">
{chr(10).join(one)}
</div>
</main>
<script>
// a link to one version (changes/#v0.42) opens it
const show = () => {{ const d = document.getElementById(location.hash.slice(1)); if (d && d.tagName === "DETAILS") {{ d.open = true; d.scrollIntoView(); }} }};
addEventListener("hashchange", show); show();
</script>
</body>
</html>
"""
