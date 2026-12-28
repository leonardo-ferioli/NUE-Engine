"""Tells IndexNow which pages of the site there are, so that Bing and the engines that share its index fetch them now.

    python tools/site/indexnow.py        (after build_site.py, once the site is published)

pages.yml runs it after every deploy. The key is the name of the one 32-digit .txt file in tools/site/static; that file is
served from the root of the site, which is how IndexNow knows the request comes from the site's owner. The key is public by
design. Google does not take IndexNow: for Google there is the sitemap and Search Console.
"""
import glob, json, os, re, sys, time, urllib.error, urllib.parse, urllib.request

from build_site import OUT, ROOT, SITE


def main():
    names = [os.path.basename(p)[:-4] for p in glob.glob(os.path.join(ROOT, "tools", "site", "static", "*.txt"))]
    keys = [n for n in names if re.fullmatch(r"[0-9a-f]{32}", n)]
    if len(keys) != 1:
        print("IndexNow: expected one key file in tools/site/static, found %d" % len(keys))
        return 1
    key, key_url = keys[0], SITE + keys[0] + ".txt"
    with open(os.path.join(OUT, "sitemap.xml"), encoding="utf-8") as f:
        urls = re.findall(r"<loc>([^<]+)</loc>", f.read())
    for _ in range(12):                      # a deploy is reachable a little after its step ends
        try:
            if urllib.request.urlopen(key_url, timeout=20).read().decode().strip() == key: break
        except (urllib.error.URLError, OSError):
            pass
        time.sleep(10)
    else:
        print("IndexNow: the key file is not reachable at", key_url)
        return 1
    body = json.dumps({"host": urllib.parse.urlsplit(SITE).netloc, "key": key, "keyLocation": key_url, "urlList": urls}).encode("utf-8")
    request = urllib.request.Request("https://api.indexnow.org/indexnow", data=body, headers={"Content-Type": "application/json; charset=utf-8"})
    try:
        with urllib.request.urlopen(request, timeout=30) as answer:
            print("IndexNow: accepted (%d) for %d pages" % (answer.status, len(urls)))
        return 0
    except urllib.error.HTTPError as e:
        print("IndexNow: refused (%d) %s" % (e.code, e.read().decode("utf-8", "replace")[:300]))
        return 1


if __name__ == "__main__":
    sys.exit(main())
