# SPDX-License-Identifier: MPL-2.0
"""tools/changelog.py: the release notes on the site, from a list as GitHub gives it"""
import json
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import changelog as c  # noqa: E402

R = "https://github.com/o/n"
rel = [{"tag_name": t, "draft": d, "published_at": None if d else "2026-12-0%dT10:00:00Z" % n, "body": b} for n, (t, d, b) in enumerate([
    ("v0.9.3", False, "- old"), ("v0.10", False, "## New\n\n- <b>a</b> (#12, thank you @some-one!)\n- **b** `x*y`\n\n### Sub\nsee https://x.org/a#7."),
    ("v0.11", True, "- secret"), ("v0.10-beta", False, None)], 1)]
with tempfile.TemporaryDirectory() as d:
    f = Path(d) / "r.json"
    f.write_text(json.dumps(rel))
    os.environ["CHANGELOG_JSON"] = str(f)
    got = c.releases(R)
assert [r["version"] for r in got] == ["0.10", "0.10-beta", "0.9.3"], got        # by number, no draft
h = c.latest(got, "0.10", R)
for want in ("<h3>New</h3>", "<h4>Sub</h4>", "<li>&lt;b&gt;a&lt;/b&gt; (<a href=\"https://github.com/o/n/issues/12\">#12</a>, thank you "
             "<a href=\"https://github.com/some-one\">@some-one</a>!)</li>", "<li><strong>b</strong> <code>x*y</code></li>",
             "<a href=\"https://x.org/a#7\">https://x.org/a#7</a>.", "../changes/"):
    assert want in h, (want, h)
p = c.page(got, R, "")
assert p.count("<details") == 3 and p.count(" open>") == 1 and "secret" not in p
try:
    c.latest(got, "0.11", R)
except SystemExit:
    pass
else:
    raise AssertionError("a version not published has no notes")
print("changelog: ok")
