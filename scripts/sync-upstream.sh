#!/bin/sh
# Rebase the port branch onto the latest upstream linux-7.1.y.
# Safe: does not push anywhere. Run from anywhere.
set -e

cd "$(dirname "$0")/../mainline-7.1"

BRANCH=rmx3830/linux-7.1

echo "== current =="
git log --oneline -1

echo "== fetching upstream linux-7.1.y (shallow) =="
git fetch --depth 1 upstream linux-7.1.y

UP=$(git rev-parse upstream/linux-7.1.y)
if git merge-base --is-ancestor "$UP" HEAD; then
    echo "already up to date with $(git describe --always "$UP")"
    exit 0
fi

echo "== rebasing $BRANCH onto upstream $(git describe --always "$UP") =="
git checkout "$BRANCH"
git rebase upstream/linux-7.1.y

echo
echo "== done: =="
git log --oneline -3
echo
echo "Push when you are happy:  git push origin $BRANCH"
