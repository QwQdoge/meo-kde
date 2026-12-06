#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
projects_root="$(cd "${repo_root}/.." && pwd)"
workspace_default="${projects_root}/MeoArch-os-workspace"
[ -d "${workspace_default}" ] || workspace_default="${projects_root}/meo-arch-os-workspace"
workspace="${1:-${MEO_WORKSPACE_ROOT:-${workspace_default}}}"
workspace_sync="${workspace}/scripts/sync-installer-to-airootfs.sh"

if [ ! -d "${workspace}/meoarch-os" ] || [ ! -x "${workspace_sync}" ]; then
  echo "Not a MeoArch ISO workspace: ${workspace}" >&2
  exit 2
fi

# The workspace owns ISO staging and its provenance gate. Keep this compatibility
# entrypoint as a delegation instead of maintaining a second, stale copy path.
exec "${workspace_sync}"
