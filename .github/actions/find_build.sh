#!/bin/bash
# find_build.sh FINGERPRINT: prints "run=ID" for a pull request's run that built and tested the files
# of this fingerprint, on Linux and on Windows, and passed.  Prints nothing if there is none.
runs() { # of the artifacts with this name that come from this repository, not from a fork
  gh api "repos/$GH_REPO/actions/artifacts?name=$1&per_page=100" --jq '.artifacts[]
    | select(.expired | not) | .workflow_run
    | select(.head_repository_id == .repository_id) | .id'
}
windows=$(runs "compiled-windows-$1")
for run in $(runs "compiled-linux-$1"); do
  grep -qx "$run" <<< "$windows" || continue
  how=$(gh api "repos/$GH_REPO/actions/runs/$run" --jq '[.path, .event, .status, .conclusion] | join(" ")')
  if [ "$how" = ".github/workflows/build.yml pull_request completed success" ]; then
    echo "Nothing to build: run $run built and tested these files." >&2
    echo "run=$run"
    exit 0
  fi
done
echo "No pull request built exactly these files, so they are built now." >&2
