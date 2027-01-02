#!/bin/sh
# One word for everything in this commit that "Build and Test" builds and tests: two commits with
# the same word give the same build.  Leaves out what starts no build (see the paths in build.yml).
git ls-tree -r HEAD -- src .github/workflows/build.yml .github/actions |
  grep -v -e '\.md$' -e '	src/docs/' | sha256sum | cut -c1-24
