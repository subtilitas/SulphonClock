#!/usr/bin/env python3
"""Renders the assembled wiki (output of tools/wiki.sh) as a static HTML site.

  tools/site.py <wiki-dir> <site-dir>

Every <page>.md becomes <page>.html; Home.md becomes index.html. Wiki links [[Page]] become links to Page.html.
The folder screens/ is copied. Needs the Python package "markdown" (tested with 3.11.4).
"""
import html, os, re, shutil, sys

try:
    import markdown
except ImportError:
    sys.exit('the Python package "markdown" is missing: python3 -m pip install markdown')

CSS = """
body{margin:0;font:16px/1.55 system-ui,sans-serif;color:#1c2030;background:#f6f7fb}
header{background:#0b0e2a;color:#fff;padding:14px 20px}
header b{letter-spacing:.2em;margin-right:18px}
header a{color:#9fe8ff;margin-right:14px;text-decoration:none;white-space:nowrap}
header a.cur{color:#fff;border-bottom:2px solid #00dcff}
main{max-width:920px;margin:0 auto;padding:8px 20px 60px}
h1{font-size:28px}h2{font-size:21px;margin-top:34px;border-bottom:1px solid #d5d9e6;padding-bottom:4px}
table{border-collapse:collapse;margin:14px 0;display:block;overflow-x:auto}
th,td{border:1px solid #d0d5e2;padding:6px 10px;text-align:left;vertical-align:top}
th{background:#e9ecf5}
code{background:#e9ecf5;padding:1px 5px;border-radius:4px;font-size:14px}
pre{background:#0b0e2a;color:#e8ecff;padding:14px;border-radius:8px;overflow-x:auto}
pre code{background:none;padding:0;color:inherit}
img{max-width:100%;image-rendering:pixelated;border:1px solid #0b0e2a;border-radius:4px;margin:4px;background:#000}
a{color:#0a58ca}
@media (prefers-color-scheme:dark){body{background:#0f1220;color:#dfe3f2}th,code{background:#1c2140}
th,td{border-color:#2c3358}h2{border-color:#2c3358}a{color:#7fc4ff}}
"""


def page_file(name):
    return "index.html" if name == "Home" else name + ".html"


def title_of(name):
    return name.replace("-", " ")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    names = sorted(f[:-3] for f in os.listdir(src) if f.endswith(".md"))
    if "Home" not in names:
        sys.exit("no Home.md in " + src)
    order = ["Home"] + [n for n in names if n != "Home"]
    os.makedirs(dst, exist_ok=True)
    missing = []

    def wikilink(m):
        target = m.group(1).strip()
        if target not in names:
            missing.append(target)
        return "[%s](%s)" % (title_of(target), page_file(target))

    for name in order:
        text = open(os.path.join(src, name + ".md"), encoding="utf-8").read()
        text = re.sub(r"\[\[([^\]|]+)\]\]", wikilink, text)
        body = markdown.markdown(text, extensions=["tables", "fenced_code"])
        nav = "".join('<a href="%s"%s>%s</a>' % (page_file(n), ' class="cur"' if n == name else "", html.escape(title_of(n)))
                      for n in order)
        page = ('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">'
                '<meta name="viewport" content="width=device-width,initial-scale=1">'
                "<title>%s - Sulphon OS</title><style>%s</style></head><body>"
                "<header><b>SULPHON OS</b>%s</header><main>%s</main></body></html>"
                % (html.escape(title_of(name)), CSS, nav, body))
        open(os.path.join(dst, page_file(name)), "w", encoding="utf-8").write(page)
    if missing:
        sys.exit("links to missing pages: " + ", ".join(sorted(set(missing))))
    screens = os.path.join(src, "screens")
    if os.path.isdir(screens):
        shutil.rmtree(os.path.join(dst, "screens"), ignore_errors=True)
        shutil.copytree(screens, os.path.join(dst, "screens"))
    open(os.path.join(dst, ".nojekyll"), "w").close()
    print("site written to %s (%d pages)" % (dst, len(order)))


if __name__ == "__main__":
    main()
