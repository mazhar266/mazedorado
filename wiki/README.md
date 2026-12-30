# The wiki

The [wiki on GitHub](https://github.com/mazhar266/mazedorado/wiki) is made from this folder and from `docs/`, `README.md` and `samples/README.md`. Do not edit pages on GitHub: the next time somebody publishes, they are overwritten.

| Change | Where |
|---|---|
| A reference page, guide or tutorial | the file in `docs/` that the last line of the page names |
| Home, quick start, sample games, troubleshooting, contributing and the like | `pages/` |
| The menu at the side | `pages/_Sidebar.md` |
| Which section of a file is which page | `FROM_DOCS` in `build.py` |

In `pages/`, a link is the name of a page (`Editor#panels`), a file of the repository (`repo:LICENSE`) or an address. Pictures are in `images/` or `docs/images/`.

## Publish

Look for mistakes, such as links that lead nowhere:

```bash
python3 wiki/build.py --check
```

The wiki is a Git repository of its own. The first time, clone it beside this one:

```bash
git clone https://github.com/mazhar266/mazedorado.wiki.git ../mazedorado.wiki
```

Then, after every change:

```bash
python3 wiki/build.py ../mazedorado.wiki
cd ../mazedorado.wiki && git add -A && git commit -m "Update the wiki" && git push
```
