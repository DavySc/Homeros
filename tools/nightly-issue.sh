#!/bin/bash
# nightly-issue.sh TITLE LOG PATTERN: puts the log's lines that match in the open issue of that title, or in a new one (nightly.yml)
set -e
body=$(printf 'Seed %s, run %s/%s/actions/runs/%s, commit %s\n\n```\n%s\n```\n' \
  "$GITHUB_RUN_ID" "$GITHUB_SERVER_URL" "$GITHUB_REPOSITORY" "$GITHUB_RUN_ID" "$(git rev-parse HEAD)" "$(grep -E "$3" "$2" | tail -40)")
n=$(gh issue list --state open --search "\"$1\" in:title" --json number --jq '.[0].number')
if [ -n "$n" ]; then gh issue comment "$n" --body "$body"; else gh issue create --title "$1" --body "$body"; fi
