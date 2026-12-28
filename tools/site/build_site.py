"""Builds the project site into _site/ from the READMEs. Standard library only.

    python tools/site/build_site.py

One page per language, made from that language's README, so the site says what the repository says. Around the text it adds
what a repository page cannot carry: a title and a description of its own, hreflang links between the languages, Open Graph
tags, schema.org data (the project, and the questions of the FAQ), a sitemap, robots.txt, and llms.txt / llms-full.txt for
assistants. .github/workflows/pages.yml runs this on every push to main and publishes the result with GitHub Pages.
"""
import html, json, os, re, shutil

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "_site")
REPO = "https://github.com/leonardo-ferioli/NUE-Engine"
RAW = "https://raw.githubusercontent.com/leonardo-ferioli/NUE-Engine/main/"
SITE = "https://leonardo-ferioli.github.io/NUE-Engine/"

# code, README, folder in the site, hreflang, name, title, description, labels (source, status, roadmap, licence)
LANGS = [
    ("en", "README.md", "", "en", "English", "NUE Engine: the runtime for statically recompiled games",
     "NUE Engine is the runtime that statically recompiled games run on. Code from any console, native on Windows, Linux, Steam Deck, Android, iOS and macOS.",
     ("Source on GitHub", "What runs today", "Roadmap", "Licence")),
    ("es", "docs/i18n/README.es.md", "es/", "es", "Español", "NUE Engine: el runtime de los juegos recompilados estáticamente",
     "NUE Engine es el runtime sobre el que corren los juegos recompilados estáticamente: código de cualquier consola, nativo en Windows, Linux, Steam Deck, Android, iOS y macOS.",
     ("Código en GitHub", "Qué corre hoy", "Hoja de ruta", "Licencia")),
    ("pt-BR", "docs/i18n/README.pt-BR.md", "pt-br/", "pt-BR", "Português", "NUE Engine: o runtime dos jogos recompilados estaticamente",
     "O NUE Engine é o runtime sobre o qual rodam os jogos recompilados estaticamente: código de qualquer console, nativo em Windows, Linux, Steam Deck, Android, iOS e macOS.",
     ("Código no GitHub", "O que roda hoje", "Roadmap", "Licença")),
    ("zh", "docs/i18n/README.zh.md", "zh/", "zh-Hans", "简体中文", "NUE Engine：静态重编译游戏的运行时",
     "NUE Engine 是承载静态重编译游戏的运行时：来自任何主机的代码，在 Windows、Linux、Steam Deck、Android、iOS 和 macOS 上原生运行。",
     ("GitHub 源码", "目前可运行的内容", "路线图", "许可证")),
    ("ja", "docs/i18n/README.ja.md", "ja/", "ja", "日本語", "NUE Engine：静的リコンパイルされたゲームのランタイム",
     "NUE Engine は、静的リコンパイルされたゲームが動くランタイムです。あらゆるゲーム機のコードが、Windows、Linux、Steam Deck、Android、iOS、macOS でネイティブに動作します。",
     ("GitHub のソース", "現在動くもの", "ロードマップ", "ライセンス")),
]
PAGE_OF = {readme: folder for _, readme, folder, *_ in LANGS}


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def write(path, text):
    full = os.path.join(OUT, path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def fix(url, src, rel):
    """A link or image of a README, as the page needs it: another language's page, a file of the site, or the file on GitHub."""
    if re.match(r"^(https?:|mailto:|#)", url): return url
    path, _, frag = url.partition("#")
    repo_path = os.path.normpath(os.path.join(os.path.dirname(src), path)).replace("\\", "/")
    if repo_path in PAGE_OF: return (rel + PAGE_OF[repo_path]) or "./"
    if repo_path.startswith("assets/"): return rel + repo_path
    return REPO + "/blob/main/" + repo_path + ("#" + frag if frag else "")


def slug(text):
    return re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", "-")


def inline(text, src, rel):
    """Inline Markdown as HTML: links (their text may hold code), code spans and bold."""
    held = []

    def basic(t):
        out = []
        for i, part in enumerate(re.split(r"(`[^`]*`)", t)):
            if i % 2: out.append("<code>%s</code>" % html.escape(part[1:-1]))
            else: out.append(re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", html.escape(part, quote=False)))
        return "".join(out)

    def link(m):
        held.append('<a href="%s">%s</a>' % (html.escape(fix(m.group(2), src, rel)), basic(m.group(1))))
        return "\x00%d\x00" % (len(held) - 1)

    text = basic(re.sub(r"\[((?:[^\]`]|`[^`]*`)+)\]\(([^)\s]+)\)", link, text))
    return re.sub(r"\x00(\d+)\x00", lambda m: held[int(m.group(1))], text)


def plain(text):
    """The text of a piece of Markdown, for the answers in the schema.org data."""
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    return re.sub(r"[`*]", "", text).strip()


def body_of(src, rel):
    """The README from its first figure on, as HTML, and the questions of its FAQ."""
    lines = read(src).split("\n")
    start = next(i for i, l in enumerate(lines) if "hero.svg" in l) - 1
    lines, out, faq, in_faq, question, i = lines[start:], [], [], False, None, 0
    attr = lambda m: '%s="%s"' % (m.group(1), html.escape(fix(m.group(2), src, rel)))
    while i < len(lines):
        l = lines[i]
        if not l.strip():
            i += 1
        elif l.startswith("```"):
            j = i + 1
            while not lines[j].startswith("```"): j += 1
            out.append("<pre><code>%s</code></pre>" % html.escape("\n".join(lines[i + 1:j])))
            i = j + 1
        elif l.startswith("<"):
            j = i
            while j < len(lines) and lines[j].strip(): j += 1
            block = re.sub(r'\b(src|href)="([^"]+)"', attr, "\n".join(lines[i:j])).replace(' width="860"', "").replace(' align="center"', ' class="figure"')
            if 'name="faq"' in block: in_faq = True
            out.append(block)
            i = j
        elif l.startswith("#"):
            level, text = len(l) - len(l.lstrip("#")), l.lstrip("#").strip()
            if level == 2: in_faq, question = (text == "FAQ" or (in_faq and question is None and not faq)), None
            if level == 3 and in_faq:
                question = [text, []]; faq.append(question)
            out.append('<h%d id="%s">%s</h%d>' % (level, slug(text), inline(text, src, rel), level))
            i += 1
        elif l.startswith("|"):
            j = i
            while j < len(lines) and lines[j].startswith("|"): j += 1
            rows = [[c.strip() for c in r.strip().strip("|").split("|")] for r in lines[i:j]]
            head, cells = rows[0], rows[2:]
            t = ["<div class=\"table\"><table><thead><tr>%s</tr></thead><tbody>" % "".join("<th>%s</th>" % inline(c, src, rel) for c in head)]
            t += ["<tr>%s</tr>" % "".join("<td>%s</td>" % inline(c, src, rel) for c in r) for r in cells]
            out.append("".join(t) + "</tbody></table></div>")
            if question: question[1].append(" ".join(plain(c) for r in cells for c in r if c))
            i = j
        elif l.startswith("- "):
            items = []
            while i < len(lines) and (lines[i].startswith("- ") or (lines[i].startswith("  ") and lines[i].strip())):
                if lines[i].startswith("- "): items.append(lines[i][2:])
                else: items[-1] += " " + lines[i].strip()
                i += 1
            out.append("<ul>%s</ul>" % "".join("<li>%s</li>" % inline(x, src, rel) for x in items))
        else:
            j = i
            while j < len(lines) and lines[j].strip() and not re.match(r"^(#|\||- |```|<)", lines[j]): j += 1
            text = " ".join(x.strip() for x in lines[i:j])
            out.append("<p>%s</p>" % inline(text, src, rel))
            if question: question[1].append(plain(text))
            i = j
    parts, opened = [], False
    for block in out:                      # every h2 opens a panel; the first figure stays above them
        if block.startswith("<h2"):
            parts.append("</section>\n<section>" if opened else "<section>")
            opened = True
        parts.append(block)
    if opened: parts.append("</section>")
    return "\n".join(parts), [(q, " ".join(a)) for q, a in faq if a]


CSS = """:root{--bg:#0b0a09;--panel:#121110;--line:#2c2924;--dim:#4d4840;--mute:#8f877a;--soft:#cfc8b8;--ink:#ece6d8;--amber:#ffa51f;
--text:Charter,'Bitstream Charter','Iowan Old Style','Palatino Linotype','Noto Serif','Songti SC','Hiragino Mincho ProN',Georgia,serif;
--mono:ui-monospace,SFMono-Regular,'SF Mono','Cascadia Mono',Menlo,Consolas,'Liberation Mono','PingFang SC','Hiragino Sans','Microsoft YaHei',monospace;
--dots:linear-gradient(90deg,#000 76%,transparent 76%),linear-gradient(#000 76%,transparent 76%)}
*{box-sizing:border-box}
html{background:var(--bg) radial-gradient(#23211c 1px,transparent 1.3px) 0 0/20px 20px;color:var(--ink);font:18px/1.6 var(--text);-webkit-text-size-adjust:100%;scroll-behavior:smooth}
body{margin:0 auto;max-width:940px;padding:0 20px 80px}
a{color:var(--ink);text-decoration-color:var(--amber);text-underline-offset:.18em}a:hover{color:var(--amber)}
a:focus-visible{outline:2px solid var(--amber);outline-offset:3px}
/* the dot matrix of the figures: heavy letters seen through a grid of square holes */
.dm{font-family:var(--mono);font-weight:800;text-transform:uppercase;letter-spacing:.05em;-webkit-mask-image:var(--dots);mask-image:var(--dots);
-webkit-mask-size:4px 4px;mask-size:4px 4px;-webkit-mask-composite:source-in;mask-composite:intersect}
.bar{display:flex;flex-wrap:wrap;align-items:center;gap:6px 26px;padding:18px 0;font:.74rem/1.6 var(--mono);letter-spacing:.06em;border-bottom:1px solid var(--line)}
.bar h1{font:700 .8rem/1 var(--mono);letter-spacing:.34em;margin:0 auto 0 0;color:var(--amber);display:flex;align-items:center;gap:12px}
.bar h1::before,li::marker{color:var(--amber)}
.bar h1::before{content:"";width:8px;height:8px;background:var(--amber);animation:blink 4s steps(1) infinite}
.bar nav{display:flex;flex-wrap:wrap;gap:2px 18px}.bar nav.lang{color:var(--mute)}
.bar nav.lang b{color:var(--ink);font-weight:400;border-bottom:1px solid var(--amber)}
.bar a{text-decoration:none;color:var(--soft)}.bar a:hover{color:var(--amber)}
header{position:relative;padding:64px 0 34px}
header .say{font-size:clamp(1.35rem,4.5vw,2.85rem);line-height:1.22;margin:0 0 26px}
header .say span{display:block;color:var(--amber)}
header .lead{font-size:1.16rem;max-width:34rem;color:var(--soft);margin:0 0 30px}
.go{display:flex;flex-wrap:wrap;gap:10px;margin:0;font:.76rem/1 var(--mono);letter-spacing:.08em;text-transform:uppercase}
.go a{position:relative;display:block;padding:13px 16px 12px;border:1px solid var(--line);border-radius:3px;background:var(--bg);text-decoration:none;color:var(--ink)}
.go a::before{content:"";position:absolute;left:-1px;top:-1px;width:13px;height:11px;border:solid var(--amber);border-width:2px 0 0 2px;border-top-left-radius:3px}
.go a:first-child{color:var(--amber);border-color:var(--amber)}.go a:hover{border-color:var(--amber);color:var(--amber)}
/* one signal runs along the rule under the header, as in the figures */
.signal{height:1px;margin-top:44px;background:linear-gradient(90deg,transparent 0,transparent 46%,var(--amber) 50%,transparent 54%,transparent 100%) 0 0/300% 100%,var(--dim);
animation:run 5s linear infinite}
main>p.figure{margin:30px 0 26px}
section{position:relative;margin:26px 0;padding:38px 36px 26px;border:1px solid var(--line);border-radius:12px;background:rgba(15,14,13,.88)}
section::before,section::after{content:"";position:absolute;width:22px;height:22px;border:solid var(--amber);pointer-events:none}
section::before{left:-1px;top:-1px;border-width:2px 0 0 2px;border-top-left-radius:12px}
section::after{right:-1px;bottom:-1px;border-width:0 2px 2px 0;border-bottom-right-radius:12px}
section p,section ul,section pre{max-width:38rem}
h2{font-size:clamp(1.05rem,3.1vw,1.55rem);line-height:1.3;margin:0 0 22px;font-family:var(--mono);font-weight:800;text-transform:uppercase;letter-spacing:.05em;
-webkit-mask-image:var(--dots);mask-image:var(--dots);-webkit-mask-size:3px 3px;mask-size:3px 3px;-webkit-mask-composite:source-in;mask-composite:intersect}
h3{font-size:1.14rem;line-height:1.35;margin:36px 0 8px;padding-left:16px;border-left:2px solid var(--amber);max-width:38rem}
p,ul{margin:0 0 16px}ul{padding-left:1.15em}li{margin:0 0 4px}
strong{color:#fff8e8}
code{font:.82em var(--mono);color:var(--amber)}
pre{background:var(--bg);border:1px solid var(--line);border-radius:4px;padding:16px 18px;overflow:auto;margin:0 0 20px}
pre code{font-size:.76rem;line-height:1.75;color:var(--soft)}
section p.figure{max-width:none;margin:26px -14px}.figure img{display:block;width:100%;height:auto}
.table{overflow-x:auto;margin:22px 0 26px}table{border-collapse:collapse;width:100%;font-size:.9rem;line-height:1.5}
th{font:400 .7rem var(--mono);letter-spacing:.1em;text-transform:uppercase;color:var(--amber);text-align:left;padding:0 18px 10px 0;border-bottom:1px solid var(--dim);vertical-align:bottom}
td{padding:12px 18px 12px 0;border-bottom:1px solid var(--line);vertical-align:top}td:first-child{min-width:9em;color:var(--ink)}td{color:var(--soft)}
th:last-child,td:last-child{padding-right:0}tr:last-child td{border-bottom:0}
footer{margin-top:40px;padding-top:20px;border-top:1px solid var(--line);font:.74rem/1.9 var(--mono);letter-spacing:.06em;color:var(--mute);display:flex;flex-wrap:wrap;gap:0 22px}
footer a{color:var(--mute);text-decoration:none}footer a:hover{color:var(--amber)}
@keyframes blink{0%,60%{opacity:1}61%,100%{opacity:.25}}
@keyframes run{from{background-position:100% 0,0 0}to{background-position:0 0,0 0}}
@media (max-width:640px){html{font-size:16.5px}body{padding:0 14px 60px}header{padding:40px 0 26px}section{padding:28px 18px 16px}section p.figure{margin:22px -8px}.signal{margin-top:32px}}
@media (prefers-reduced-motion:reduce){*{animation:none!important;scroll-behavior:auto!important}}
"""


def page(lang, src, folder, hreflang, name, title, desc, labels):
    rel = "../" if folder else ""
    url = SITE + folder
    body, faq = body_of(src, rel)
    say = re.search(r'<h3 align="center">(.*?)<br>(.*?)</h3>', read(src))
    lead = re.search(r'</h3>\s*<p align="center">\s*(.*?)\s*</p>', read(src), re.S).group(1)
    alts = "".join('<link rel="alternate" hreflang="%s" href="%s">' % (h, SITE + f) for _, _, f, h, *_ in LANGS)
    alts += '<link rel="alternate" hreflang="x-default" href="%s">' % SITE
    project = {"@context": "https://schema.org", "@type": "SoftwareSourceCode", "name": "NUE Engine", "description": desc, "url": url,
               "codeRepository": REPO, "programmingLanguage": ["C", "C++"],
               "runtimePlatform": ["Windows", "Linux", "SteamOS", "Android", "iOS", "macOS"],
               "license": "https://www.gnu.org/licenses/agpl-3.0.html", "inLanguage": hreflang, "image": SITE + "assets/social-preview.png",
               "author": {"@type": "Person", "name": "Leonardo Ferioli"}}
    questions = {"@context": "https://schema.org", "@type": "FAQPage", "inLanguage": hreflang,
                 "mainEntity": [{"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}} for q, a in faq]}
    ld = "".join('<script type="application/ld+json">%s</script>' % json.dumps(d, ensure_ascii=False) for d in (project, questions))
    switch = " ".join("<b>%s</b>" % n if c == lang else '<a href="%s" hreflang="%s" lang="%s">%s</a>' % ((rel + f) or "./", h, h, n)
                      for c, _, f, h, n, *_ in LANGS)
    links = [(REPO, labels[0]), (REPO + "/blob/main/docs/STATUS.md", labels[1]), (REPO + "/blob/main/docs/ROADMAP.md", labels[2]),
             (REPO + "/blob/main/LICENSING.md", labels[3])]
    nav = " ".join('<a href="%s">%s</a>' % (u, t) for u, t in links)
    e = lambda s: html.escape(s, quote=True)
    return ('<!doctype html>\n<html lang="%s">\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=device-width,initial-scale=1">\n'
            '<title>%s</title>\n<meta name="description" content="%s">\n<link rel="canonical" href="%s">\n%s\n'
            '<meta property="og:type" content="website"><meta property="og:site_name" content="NUE Engine"><meta property="og:title" content="%s">'
            '<meta property="og:description" content="%s"><meta property="og:url" content="%s"><meta property="og:image" content="%sassets/social-preview.png">'
            '<meta property="og:image:width" content="1280"><meta property="og:image:height" content="640"><meta property="og:locale" content="%s">'
            '<meta name="twitter:card" content="summary_large_image">\n<meta name="color-scheme" content="dark"><meta name="theme-color" content="#0b0a09">\n'
            '<link rel="icon" type="image/svg+xml" href="%sicon.svg">\n<link rel="stylesheet" href="%sstyle.css">\n%s\n</head>\n<body>\n'
            '<div class="bar"><h1>NUE ENGINE</h1><nav class="lang" aria-label="Language">%s</nav></div>\n'
            '<header>\n<p class="say dm">%s<span>%s</span></p>\n<p class="lead">%s</p>\n<p class="go">%s</p>\n<div class="signal"></div>\n</header>\n'
            '<main>\n%s\n</main>\n<footer>%s</footer>\n</body>\n</html>\n'
            % (hreflang, e(title), e(desc), url, alts, e(title), e(desc), url, SITE, hreflang.replace("-", "_"), rel, rel, ld,
               switch, say.group(1), say.group(2), lead, nav, body, nav)), len(faq)


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    shutil.copytree(os.path.join(ROOT, "assets"), os.path.join(OUT, "assets"))
    static = os.path.join(ROOT, "tools", "site", "static")     # served as they are from the root of the site (site verification files)
    for name in sorted(os.listdir(static)) if os.path.isdir(static) else []:
        shutil.copy(os.path.join(static, name), os.path.join(OUT, name))
    write("style.css", CSS)
    write(".nojekyll", "")
    write("icon.svg", '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><rect width="32" height="32" rx="6" fill="#0b0a09"/>'
          '<path d="M7 24V8l10 16V8M21 8h5M21 16h4M21 24h5" fill="none" stroke="#ffa51f" stroke-width="3"/></svg>\n')
    for lang, src, folder, hreflang, name, title, desc, labels in LANGS:
        text, n = page(lang, src, folder, hreflang, name, title, desc, labels)
        write(folder + "index.html", text)
        print("%-6s %-10s %7d bytes, %d questions" % (lang, folder or "/", len(text.encode("utf-8")), n))
    urls = "".join("<url><loc>%s</loc>%s</url>\n" % (SITE + f, "".join(
        '<xhtml:link rel="alternate" hreflang="%s" href="%s"/>' % (h, SITE + g) for _, _, g, h, *_ in LANGS)) for _, _, f, *_ in LANGS)
    write("sitemap.xml", '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" '
          'xmlns:xhtml="http://www.w3.org/1999/xhtml">\n%s</urlset>\n' % urls)
    write("robots.txt", "User-agent: *\nAllow: /\n\nSitemap: %ssitemap.xml\n" % SITE)
    write("404.html", '<!doctype html><html lang="en"><meta charset="utf-8"><title>Not found: NUE Engine</title><link rel="stylesheet" href="%sstyle.css">'
          '<body><header><h1>NUE ENGINE</h1><p class="say">This page does not exist.<span><a href="%s">Go to the front page.</a></span></p></header></body></html>\n' % (SITE, SITE))
    en = LANGS[0]
    docs = [("README.md", "README", "What NUE Engine is, the consoles it targets, the devices it runs on, the runtime, upscaling, the FAQ"),
            ("docs/STATUS.md", "Status", "What runs today, module by module, with what is tested and what is not"),
            ("docs/ROADMAP.md", "Roadmap", "The order NUE takes the consoles in, and what carries over at each step"),
            ("LICENSING.md", "Licensing", "AGPL-3.0-only or a commercial licence, and the additional permission for vendor runtimes"),
            ("docs/ARCHITECTURE.md", "Architecture", "How the runtime is put together"),
            ("docs/API.md", "Native API", "The C API a game or a tool calls"),
            ("docs/ABI.md", "The two ABIs", "The native ABI and the legacy ABI"),
            ("docs/LEGACY_LAYERS.md", "Writing a legacy layer", "What the layer of a console is made of"),
            ("docs/REVERSE_ENGINEERING.md", "Reverse engineering with NUE", "Record, replay and compare what a game calls"),
            ("docs/UPSCALING.md", "Upscaling", "The upscaling and frame generation API"),
            ("docs/AUDIO.md", "Audio", "Codecs, signal processing and spatial sound"),
            ("docs/GFX.md", "Graphics", "The graphics context on NUE's own bgfx"),
            ("docs/LEGACY_X360.md", "Xbox 360", "The static recompiler and the XMA unit"),
            ("src/legacy/d3d9/docs/D3D9_BGFX.md", "Direct3D 9", "The Direct3D 9 layer and its measurements")]
    write("llms.txt", "# NUE Engine\n\n> %s\n\nNUE Engine is not an emulator: a game's machine code is translated ahead of time by a static recompiler and linked against "
          "NUE, which stands in for the console's system, graphics, sound and controllers. Source: %s\n\n## Documents\n\n%s\n\n## Languages\n\n%s\n\n## Optional\n\n"
          "- [Everything in one file](%sllms-full.txt): the README, the status, the roadmap and the licensing page\n"
          % (en[6], REPO, "\n".join("- [%s](%s%s): %s" % (t, RAW, p, d) for p, t, d in docs),
             "\n".join("- [%s](%s%s)" % (n, SITE, f) for _, _, f, _, n, *_ in LANGS), SITE))
    write("llms-full.txt", "\n\n---\n\n".join("<!-- %s -->\n\n%s" % (p, read(p).strip()) for p in ("README.md", "docs/STATUS.md", "docs/ROADMAP.md", "LICENSING.md")) + "\n")
    print("sitemap.xml, robots.txt, llms.txt, llms-full.txt, 404.html written to", os.path.relpath(OUT, ROOT))


if __name__ == "__main__":
    main()
