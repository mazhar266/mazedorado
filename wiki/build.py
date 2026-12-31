#!/usr/bin/env python3
"""Makes the GitHub wiki out of the documentation of this repository.

    python3 wiki/build.py <folder>      write all pages into the folder, for example a clone of the wiki
    python3 wiki/build.py --check       only look for mistakes, such as links that lead nowhere

The reference pages come from docs/, README.md and samples/README.md, so nothing has to be written twice.
What exists only in the wiki is in wiki/pages, and its pictures are in wiki/images. README.md here says how to publish.
"""
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HERE = ROOT / "wiki"
REPOSITORY = "https://github.com/mazhar266/mazedorado"
WIKI = REPOSITORY + "/wiki"
PICTURES = "https://raw.githubusercontent.com/wiki/mazhar266/mazedorado/images"

# Page of the wiki: (title, file, sections with ## to take or None for all, sections to leave out)
FROM_DOCS = {
    "Install": ("Install", "README.md", ["Start with a package"], []),
    "Build-from-Source": ("Build from source", "README.md", ["Build", "Run"], []),
    "Testing-and-Packages": ("Testing and packages", "README.md", ["Test", "Packages"], []),
    "Tutorial-2D": ("Tutorial: your first 2D game", "docs/tutorial.md", None, []),
    "Tutorial-3D": ("Tutorial: your first 3D game", "docs/tutorial-3d.md", None, []),
    "Engine-Guide": ("Engine guide", "docs/guide.md", None, []),
    "Editor": ("Editor", "docs/editor.md", None, []),
    "Project-Files": ("Project files", "docs/architecture.md", ["Project folder"], []),
    "Player-Options": ("Player options", "docs/architecture.md", ["maze_player"], []),
    "3D-Modules": ("3D modules", "docs/architecture.md", ["3D modules"], []),
    "Architecture": ("Architecture", "docs/architecture.md", None, ["Project folder", "maze_player", "3D modules"]),
    "Components": ("Components", "docs/components.md", None, ["# Components for 3D scenes"]),
    "Components-3D": ("Components for 3D scenes", "docs/components.md", ["# Components for 3D scenes"], []),
    "Lua-API": ("Lua API", "docs/lua-api.md", None, ["3D scenes"]),
    "Lua-API-3D": ("Lua API for 3D scenes", "docs/lua-api.md", ["3D scenes"], []),
    "Sample-Details": ("Sample details", "samples/README.md", None, []),
    "Roadmap": ("Roadmap", "docs/plan.md", None, []),
    "Consoles-and-Phones": ("Consoles and phones", "docs/platforms/README.md", None, []),
    "Plan-Android": ("Android", "docs/platforms/android.md", None, []),
    "Plan-iOS": ("iPhone and iPad", "docs/platforms/ios.md", None, []),
    "Plan-Xbox": ("Xbox Series X and S", "docs/platforms/xbox.md", None, []),
    "Plan-PS5": ("PlayStation 5", "docs/platforms/ps5.md", None, []),
    "Plan-Switch-2": ("Nintendo Switch 2", "docs/platforms/switch-2.md", None, []),
}

mistakes = []


def slug(heading):
    """The anchor that GitHub gives to a heading."""
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", heading).replace("`", "").replace("*", "").strip().lower()
    return re.sub(r"[^\w\- ]", "", text).replace(" ", "-")


def lines_with_code(text):
    """Every line, and whether it belongs to a block of code."""
    fence = None
    for line in text.split("\n"):
        mark = re.match(r"\s*(```+|~~~+)", line)
        if mark and fence is None:
            fence = mark.group(1)
            yield line, True
        elif mark and line.strip() == fence:
            fence = None
            yield line, True
        else:
            yield line, fence is not None


def anchors(text):
    found, seen = [], {}
    for line, code in lines_with_code(text):
        heading = None if code else re.match(r"(#{1,6}) +(.+)", line)
        if heading:
            name = slug(heading.group(2))
            count = seen.get(name, 0)
            seen[name] = count + 1
            found.append(name if count == 0 else f"{name}-{count}")
    return found


def sections(text):
    """The part before the first section, and then (name, text) of each. A later "# X" is one section with all below."""
    parts, name, whole, first = [], "", False, True
    current = []
    for line, code in lines_with_code(text):
        top = None if code else re.match(r"# +(.+)", line)
        second = None if code else re.match(r"## +(.+)", line)
        if top and first:
            first = False
            continue  # the title: the wiki shows the name of the page
        if top or (second and not whole):
            parts.append((name, "\n".join(current)))
            name, whole, current = ("# " + top.group(1), True, []) if top else (second.group(1), False, [])
        current.append(line)
    parts.append((name, "\n".join(current)))
    return parts


def cut(page):
    title, file, take, leave = FROM_DOCS[page]
    parts = sections((ROOT / file).read_text(encoding="utf-8"))
    names = [name for name, _ in parts]
    for name in (take or []) + leave:
        if name not in names:
            mistakes.append(f"{page}: {file} has no section '{name}'")
    if take:
        text = "\n".join(part for name, part in parts if name in take)
        if len(take) == 1 and text:  # its heading is the title of the page
            text = text.split("\n", 1)[1]
    else:
        text = "\n".join(part for name, part in parts if name not in leave)
    return text.strip() + "\n"


def convert(page, text, file, where):
    """Links in `text`, which stands in `file`, for the wiki. `where`: (file, anchor) -> page."""
    folder = (ROOT / file).parent

    def link(match):
        bang, label, target = match.groups()
        if re.match(r"(https?|mailto):", target):
            return match.group(0)
        path, _, anchor = target.partition("#")
        full = (folder / path).resolve() if path else (ROOT / file).resolve()
        if not full.exists():
            mistakes.append(f"{page}: {target} does not exist")
            return match.group(0)
        name = full.relative_to(ROOT).as_posix()
        if bang:
            used_pictures.add(full)
            return f"![{label}]({PICTURES}/{full.name})"
        if (name, "") in where:
            there = where.get((name, anchor))
            if there is None:
                mistakes.append(f"{page}: {name} has no heading '{anchor}'")
                return match.group(0)
            title_of = slug(FROM_DOCS[there][0])
            known = page_anchors[there]
            end = f"#{anchor}" if anchor and anchor in known and anchor != title_of else ""
            return f"[{label}]({WIKI}/{there}{end})"
        kind = "tree" if full.is_dir() else "blob"
        return f"[{label}]({REPOSITORY}/{kind}/main/{name}{'#' + anchor if anchor else ''})"

    out = []
    for line, code in lines_with_code(text):
        if not code:
            line = re.sub(r"(!?)\[((?:[^\[\]]|\[[^\]]*\])*)\]\(([^()\s]+)\)", link, line)
        out.append(line)
    return "\n".join(out)


def convert_own(page, text):
    """Pages of wiki/pages: `(Page-Name#anchor)` is a page, `(images/x.png)` a picture, `(repo:path)` a file."""

    def link(match):
        bang, label, target = match.groups()
        if re.match(r"(https?|mailto):", target):
            return match.group(0)
        path, _, anchor = target.partition("#")
        if bang:
            found = next((p for p in (HERE / path, ROOT / "docs" / path) if p.exists()), None)
            if not found:
                mistakes.append(f"{page}: the picture {path} does not exist")
                return match.group(0)
            used_pictures.add(found)
            return f"![{label}]({PICTURES}/{found.name})"
        if path.startswith("repo:"):
            file = ROOT / path[5:]
            if not file.exists():
                mistakes.append(f"{page}: {path} does not exist")
            kind = "tree" if file.is_dir() else "blob"
            return f"[{label}]({REPOSITORY}/{kind}/main/{path[5:]}{'#' + anchor if anchor else ''})"
        there = path or page
        if there not in page_anchors:
            mistakes.append(f"{page}: there is no page {there}")
        elif anchor and anchor not in page_anchors[there]:
            mistakes.append(f"{page}: {there} has no heading '{anchor}'")
        return f"[{label}]({WIKI}/{there}{'#' + anchor if anchor else ''})"

    return "\n".join(line if code else re.sub(r"(!?)\[((?:[^\[\]]|!?\[[^\]]*\](?:\([^)]*\))?)*)\]\(([^()\s]+)\)", link, line)
                     for line, code in lines_with_code(text))


own = {p.stem: p.read_text(encoding="utf-8") for p in sorted((HERE / "pages").glob("*.md"))}
raw = {page: cut(page) for page in FROM_DOCS}
page_anchors = {page: anchors(text) for page, text in {**raw, **own}.items()}
used_pictures = set()


def build():
    # Which page has a heading of a file. A file's top goes to the page that has the beginning of the file.
    where = {}
    for page, (_, file, take, _) in FROM_DOCS.items():
        if take is None:
            where[(file, "")] = page
        for anchor in page_anchors[page]:
            where.setdefault((file, anchor), page)
        for name in take or []:  # headings that became the title of a page
            where.setdefault((file, slug(name.lstrip("# "))), page)
    where[("README.md", "")] = "Install"
    pages = {}
    for page, (title, file, _, _) in FROM_DOCS.items():
        note = f"*This page is made from [`{file}`]({REPOSITORY}/blob/main/{file}). Change it there, not here.*"
        pages[page] = f"{convert(page, raw[page], file, where)}\n---\n\n{note}\n"
    for page, text in own.items():
        if page in pages:
            mistakes.append(f"{page}: made from the documentation, and also in wiki/pages")
        pages[page] = convert_own(page, text)
    sidebar = own.get("_Sidebar", "")
    for page in pages:
        if not page.startswith("_") and f"({page})" not in sidebar:
            mistakes.append(f"_Sidebar: does not lead to {page}")
    names = [p.name for p in used_pictures]
    for name in {n for n in names if names.count(n) > 1}:
        mistakes.append(f"two pictures have the name {name}")
    for picture in (HERE / "images").iterdir():
        if picture not in used_pictures:
            mistakes.append(f"wiki/images/{picture.name} is not used")
    return pages


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    pages = build()
    if mistakes:
        sys.exit("\n".join(sorted(set(mistakes))))
    if sys.argv[1] != "--check":
        out = Path(sys.argv[1])
        if not out.is_dir():
            sys.exit(f"{out} is not a folder")
        (out / "images").mkdir(exist_ok=True)
        for page, text in pages.items():
            (out / f"{page}.md").write_text(text, encoding="utf-8", newline="\n")
        for picture in used_pictures:
            shutil.copyfile(picture, out / "images" / picture.name)
        for old in sorted(out.glob("*.md")):
            if old.stem not in pages:
                print(f"{old.name} is not made here any more; delete it if you did not write it yourself")
    print(f"{len(pages)} pages, {len(used_pictures)} pictures, no mistakes")


if __name__ == "__main__":
    main()
