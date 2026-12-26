#!/usr/bin/env bash
# Shared checks for the git guardrails hook.
# Sourced from pre-tool-use.sh; not executable on its own.

# Print the current branch, or nothing when HEAD is detached.
git_guardrails_branch() {
  git symbolic-ref --quiet --short HEAD 2>/dev/null || true
}

git_guardrails_is_protected() {
  case "${1:-}" in
    main | master) return 0 ;;
    *) return 1 ;;
  esac
}

GIT_GUARDRAILS_RESTORE_PATTERN="git restore[^;&|]*[[:space:]](\.|-f|--[[:space:]]*\.)([[:space:]]|$)"

# Patterns that are destructive no matter which branch is checked out.
GIT_GUARDRAILS_PATTERNS=(
  "git reset[^;&|]*[[:space:]]--hard"
  "git clean[^;&|]*[[:space:]](-[a-zA-Z]*f|--force)"
  "git branch[^;&|]*[[:space:]](-D|--delete[[:space:]]+--force)"
  "git checkout[^;&|]*[[:space:]](\.|-f|--[[:space:]]*\.)([[:space:]]|$)"
  "$GIT_GUARDRAILS_RESTORE_PATTERN"
  "git push[^;&|]*[[:space:]](-f|--force)([[:space:]]|$)"
  "git push[^;&|]*[[:space:]]\+[^[:space:]]+"
)

# True when a `git restore` only touches the index, so it cannot discard worktree
# changes: --staged/-S is present and --worktree/-W and --force/-f are absent.
git_guardrails_restore_staged_only() {
  local cmd="$1" token
  local -a tokens
  read -r -a tokens <<<"$cmd"

  local staged=0 worktree=0 force=0
  for token in "${tokens[@]}"; do
    case "$token" in
      --staged | -S) staged=1 ;;
      --worktree | -W) worktree=1 ;;
      -f | --force) force=1 ;;
      -[SWf]*)
        [[ "$token" == *S* ]] && staged=1
        [[ "$token" == *W* ]] && worktree=1
        [[ "$token" == *f* ]] && force=1
        ;;
    esac
  done

  [ "$staged" -eq 1 ] && [ "$worktree" -eq 0 ] && [ "$force" -eq 0 ]
}

# Print a reason and return 0 when the command matches a dangerous pattern.
git_guardrails_dangerous_violation() {
  local cmd="$1" pattern
  for pattern in "${GIT_GUARDRAILS_PATTERNS[@]}"; do
    if [ "$pattern" = "$GIT_GUARDRAILS_RESTORE_PATTERN" ] &&
      git_guardrails_restore_staged_only "$cmd"; then
      continue
    fi
    if printf '%s\n' "$cmd" | grep -Eq "$pattern"; then
      printf "BLOCKED: matches dangerous pattern '%s'." "$pattern"
      return 0
    fi
  done
  return 1
}

git_guardrails_is_git_subcommand() {
  local cmd="$1" subcommand="$2"
  printf '%s\n' "$cmd" |
    grep -Eq "(^|[;&|])[[:space:]]*git([[:space:]][^;&|]*)?[[:space:]]${subcommand}([[:space:]]|$)"
}

# Destination of the first refspec after `git push`, if one is present.
git_guardrails_push_destination() {
  local cmd="$1" token
  local -a tokens
  read -r -a tokens <<<"$cmd"

  local seen_push=0 seen_remote=0
  for token in "${tokens[@]}"; do
    if [ "$seen_push" -eq 0 ]; then
      [ "$token" = "push" ] && seen_push=1
      continue
    fi
    case "$token" in
      -*) continue ;;
    esac
    if [ "$seen_remote" -eq 0 ]; then
      seen_remote=1
      continue
    fi
    token="${token#+}"
    printf '%s' "${token##*:}"
    return 0
  done
  return 0
}

# Print a reason and return 0 when a commit or push targets main/master.
git_guardrails_protected_violation() {
  local cmd="$1"
  [ "${GIT_BIGPOWERS_LAND:-0}" = "1" ] && return 1

  local branch
  branch=$(git_guardrails_branch)
  git_guardrails_is_protected "$branch" || return 1

  if git_guardrails_is_git_subcommand "$cmd" "commit"; then
    printf "Direct commits to protected branch '%s' are forbidden; use a feature branch (or GIT_BIGPOWERS_LAND=1 for a solo land)." "$branch"
    return 0
  fi

  if git_guardrails_is_git_subcommand "$cmd" "push"; then
    local destination
    destination=$(git_guardrails_push_destination "$cmd")
    if [ -z "$destination" ] || [ "$destination" = "HEAD" ] ||
      git_guardrails_is_protected "$destination"; then
      printf "Direct pushes to protected branch '%s' are forbidden; push a feature branch (or GIT_BIGPOWERS_LAND=1 for a solo land)." "$branch"
      return 0
    fi
  fi
  return 1
}

git_guardrails_conventional_subject() {
  local subject="$1"
  [[ "$subject" =~ ^(feat|fix|docs|style|refactor|perf|test|build|ci|chore|revert)(\([^\)]+\))?!?:\ .+ ]] && return 0
  [[ "$subject" == Merge\ * ]] && return 0
  return 1
}

# First `-m`/`--message` subject, empty when the message comes from an editor.
git_guardrails_commit_subject() {
  local cmd="$1" subject=""
  if [[ "$cmd" =~ (^|[[:space:]])-m[[:space:]]*\"([^\"]*)\" ]]; then
    subject="${BASH_REMATCH[2]}"
  elif [[ "$cmd" =~ (^|[[:space:]])-m[[:space:]]*\'([^\']*)\' ]]; then
    subject="${BASH_REMATCH[2]}"
  elif [[ "$cmd" =~ (^|[[:space:]])-m[[:space:]]+([^[:space:]]+) ]]; then
    subject="${BASH_REMATCH[2]}"
  elif [[ "$cmd" =~ --message=\"([^\"]*)\" ]]; then
    subject="${BASH_REMATCH[1]}"
  elif [[ "$cmd" =~ --message=([^[:space:]]+) ]]; then
    subject="${BASH_REMATCH[1]}"
  fi
  printf '%s' "$subject"
}

# Print a reason and return 0 when a commit subject is not Conventional Commits.
git_guardrails_message_violation() {
  local cmd="$1"
  git_guardrails_is_git_subcommand "$cmd" "commit" || return 1

  local subject
  subject=$(git_guardrails_commit_subject "$cmd")
  [ -z "$subject" ] && return 1
  git_guardrails_conventional_subject "$subject" && return 1

  printf "Commit message is not a Conventional Commit: '%s'. Use e.g. 'fix: ...' or 'feat(scope): ...'." "$subject"
  return 0
}

# Print the first violation reason and return 0; return 1 when the command is safe.
git_guardrails_violation() {
  local cmd="$1" reason
  if reason=$(git_guardrails_dangerous_violation "$cmd"); then
    printf '%s' "$reason"
    return 0
  fi
  if reason=$(git_guardrails_protected_violation "$cmd"); then
    printf '%s' "$reason"
    return 0
  fi
  if reason=$(git_guardrails_message_violation "$cmd"); then
    printf '%s' "$reason"
    return 0
  fi
  return 1
}
