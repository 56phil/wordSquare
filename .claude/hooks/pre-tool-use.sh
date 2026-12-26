#!/usr/bin/env bash
# Blocks dangerous git commands, protected-branch commits/pushes, and
# non-Conventional-Commits messages.
#
# Requires jq on PATH.
# GIT_GUARDRAILS_MODE: claude (default) | cursor | gemini
#   claude/cursor: stderr message, exit 2 on block, exit 0 on allow
#   gemini: JSON decision on stdout, exit 0 always
# GIT_BIGPOWERS_LAND=1: allow commits and pushes on main/master (solo land)

set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=lib/git-guardrails-core.sh
. "$SCRIPT_DIR/lib/git-guardrails-core.sh"

INPUT=$(cat)
COMMAND=$(echo "$INPUT" | jq -r '.command // .tool_input.command // empty')
MODE="${GIT_GUARDRAILS_MODE:-claude}"

if [ -z "$COMMAND" ]; then
  if [ "$MODE" = "gemini" ]; then
    echo '{"decision":"allow"}'
  fi
  exit 0
fi

REASON=""
if reason=$(git_guardrails_violation "$COMMAND"); then
  REASON="BLOCKED: '$COMMAND'. $reason The user has prevented you from doing this."
fi

if [ -n "$REASON" ]; then
  case "$MODE" in
    gemini)
      jq -nc --arg reason "$REASON" '{decision: "deny", reason: $reason}'
      exit 0
      ;;
    claude | cursor | *)
      echo "$REASON" >&2
      exit 2
      ;;
  esac
fi

if [ "$MODE" = "gemini" ]; then
  echo '{"decision":"allow"}'
fi
exit 0
