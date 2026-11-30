#!/usr/bin/env python3
"""Reads, checks and raises a plugin's version, which lives in two places:

  <plugin>/plugin.json   "version": "X.Y.Z"
  <plugin>/src/*.cpp     info.version = NNNN;   // X.Y.Z.0     (what the plugin reports to the host)

NNNN is X*1000 + Y*100 + Z*10, the SDK's four-digit form (1.1.0 -> 1100), so Y and Z go up to 9.

  plugin_version.py show  <plugin>                    prints X.Y.Z
  plugin_version.py check <plugin>                    fails unless both places agree
  plugin_version.py bump  <plugin> patch|minor|major  writes the next version to both places, prints it
"""
import json
import pathlib
import re
import sys

SRC_RE = re.compile(r"(info\.version\s*=\s*)(\d+)(\s*;[ \t]*)(//[^\n]*)?")


def fail(msg):
    sys.exit("::error::" + msg)


def parse(version):
    m = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)", version or "")
    if not m:
        fail("version %r is not X.Y.Z" % version)
    return tuple(int(x) for x in m.groups())


def code(v):
    major, minor, patch = v
    if minor > 9 or patch > 9:
        fail("%d.%d.%d does not fit the plugin's four-digit version (minor and patch go up to 9)" % v)
    return major * 1000 + minor * 100 + patch * 10


def source(plugin):
    hits = [p for p in sorted(pathlib.Path(plugin, "src").rglob("*.cpp")) if SRC_RE.search(p.read_text(encoding="utf-8"))]
    if len(hits) != 1:
        fail("expected one file with 'info.version = ...;' in %s/src, found %d" % (plugin, len(hits)))
    return hits[0]


def manifest(plugin):
    path = pathlib.Path(plugin, "plugin.json")
    if not path.is_file():
        fail("%s not found" % path)
    return path


def show(plugin):
    return parse(json.loads(manifest(plugin).read_text(encoding="utf-8")).get("version"))


def check(plugin):
    v = show(plugin)
    src = source(plugin)
    found = int(SRC_RE.search(src.read_text(encoding="utf-8")).group(2))
    if found != code(v):
        fail("%s/plugin.json says %d.%d.%d, but %s has info.version = %d (expected %d)" % ((plugin,) + v + (src, found, code(v))))
    return v


def bump(plugin, kind):
    major, minor, patch = check(plugin)
    new = {"major": (major + 1, 0, 0), "minor": (major, minor + 1, 0), "patch": (major, minor, patch + 1)}.get(kind)
    if new is None:
        fail("bump must be patch, minor or major, not %r" % kind)
    text = "%d.%d.%d" % new
    path = manifest(plugin)
    old_json = path.read_text(encoding="utf-8")
    new_json, n = re.subn(r'("version"\s*:\s*")[^"]*(")', r"\g<1>%s\g<2>" % text, old_json, count=1)
    if n != 1:
        fail("no \"version\" in %s" % path)
    src = source(plugin)
    new_src = SRC_RE.sub(lambda m: "%s%d%s// %s.0" % (m.group(1), code(new), m.group(3) or " ", text),
                         src.read_text(encoding="utf-8"), count=1)
    path.write_text(new_json, encoding="utf-8")
    src.write_text(new_src, encoding="utf-8")
    check(plugin)
    return new


def main(argv):
    if len(argv) < 3 or argv[1] not in ("show", "check", "bump") or (argv[1] == "bump") != (len(argv) == 4):
        sys.exit(__doc__)
    cmd, plugin = argv[1], argv[2].rstrip("/")
    v = {"show": lambda: show(plugin), "check": lambda: check(plugin), "bump": lambda: bump(plugin, argv[3])}[cmd]()
    print("%d.%d.%d" % v)


if __name__ == "__main__":
    main(sys.argv)
