#!/usr/bin/env python3
"""Renders docsite/site/**/*.html from the content modules in docsite/content/.

The generated pages are not committed: the Docs workflow runs this before it
deploys, and git ignores the output. Run `python docsite/generate_site.py` to
preview the site locally after editing a content module or the shared layout
in _shared.py. Only the static assets under site/assets are tracked. The API
reference (site/engine/api/) is built separately by generate_api.py in CI.
"""
import json

from _shared import SITE, build_search_index, write
from content import components, editor, engine, overview, releases, theory  # importing registers each module's pages

MODULES = [overview, engine, theory, components, editor, releases]


def main():
    rendered = {}
    for module in MODULES:
        rendered.update(module.build())
    for path, html_text in rendered.items():
        write(SITE / path, html_text)
    write(SITE / "assets" / "search-index.json", json.dumps(build_search_index(rendered)))


if __name__ == "__main__":
    main()
