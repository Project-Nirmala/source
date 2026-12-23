#!/bin/sh
set -eu

# make a copy of build/repo to ~/nirmala-repo before running the script

SRC=${REPO_SRC:-build/repo}
DIR=${PUBLISH_DIR:-$HOME/nirmala-repo}
BRANCH=${PUBLISH_BRANCH:-gh-pages}

[ -f "$SRC/APPINDEX" ] || { echo "no $SRC/APPINDEX, run make repo first" >&2; exit 1; }
[ -d "$DIR/.git" ] || { echo "$DIR is not a git checkout" >&2; exit 1; }

find "$DIR" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
tar -C "$SRC" --exclude=.git -cf - . | tar -C "$DIR" -xf -
touch "$DIR/.nojekyll"

cd "$DIR"
git add -A
if [ -z "${SQUASH:-}" ]; then
    git diff --cached --quiet && { echo "nothing new to push"; exit 0; }
    git commit -qm "update repo $(date +%F)"
    git push -q origin "$BRANCH"
else
    git checkout -q --orphan publish-tmp
    git add -A
    git commit -qm "update repo $(date +%F)"
    git branch -M "$BRANCH"
    git push -qf origin "$BRANCH"
fi
echo pushed
