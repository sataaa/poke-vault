#!/usr/bin/env bash
# runner-check.sh OUT_DIR -- coverage.sh with the compiler of GitHub's ubuntu-latest runner.
#
# Runs it in a container of the runner's Ubuntu (podman, or docker with ENGINE=docker), as an ordinary
# user: some tests need a file nobody may read, which root can. The repository is mounted read-only.
# When GitHub moves ubuntu-latest to a newer Ubuntu, change UBUNTU (and docs/building.md).
set -euo pipefail
UBUNTU="${UBUNTU:-26.04}"
ENGINE="${ENGINE:-podman}"
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[[ $# == 1 ]] || { echo "usage: runner-check.sh OUT_DIR" >&2; exit 2; }
python3 "$REPO/tools/host-build/sources.py" # a moment, before the minutes below
OUT="$(realpath -m "$1")"
mkdir -p "$OUT"

IMAGE="poke-vault-tests:$UBUNTU" # built once
"$ENGINE" build -q -t "$IMAGE" - <<EOF
FROM docker.io/library/ubuntu:$UBUNTU
RUN apt-get update && apt-get install -y --no-install-recommends g++ git python3 && rm -rf /var/lib/apt/lists/*
EOF

user=(--user "$(id -u):$(id -g)")
[[ "$ENGINE" != podman ]] || user+=(--userns=keep-id)
# At the same paths as here; the .git folder too, which is elsewhere for a second worktree.
git_dir="$(git -C "$REPO" rev-parse --path-format=absolute --git-common-dir)"
"$ENGINE" run --rm "${user[@]}" -v "$REPO:$REPO:ro" -v "$git_dir:$git_dir:ro" -v "$OUT:$OUT" -w "$REPO" \
    -e PYTHONDONTWRITEBYTECODE=1 "$IMAGE" bash tools/coverage/coverage.sh "$OUT/coverage"
