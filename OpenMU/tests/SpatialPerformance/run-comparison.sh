#!/usr/bin/env bash
# From a clean checkout of the candidate. Builds detached copies; never rewrites an existing branch.
set -euo pipefail
repo=$(git rev-parse --show-toplevel)
base=${1:-2afded8254b69f22a814c10bfa677ca52afa5a84}
head=$(git -C "$repo" rev-parse HEAD)
scratch=$(mktemp -d)
out=${2:-"$PWD/spatial-results"}
mkdir -p "$out"
cleanup() {
  git -C "$repo" worktree remove --force "$scratch/base" 2>/dev/null || true
  git -C "$repo" worktree remove --force "$scratch/candidate" 2>/dev/null || true
  rmdir "$scratch" 2>/dev/null || true
}
trap cleanup EXIT
git -C "$repo" worktree add --detach "$scratch/base" "$base"
git -C "$repo" worktree add --detach "$scratch/candidate" "$head"
fixture=OpenMU/tests/MUnique.OpenMU.Tests
cp "$scratch/candidate/$fixture/SpatialLoadBenchmark.cs" "$scratch/base/$fixture/"
export DOTNET_PROCESSOR_COUNT=${DOTNET_PROCESSOR_COUNT:-4} OPENMU_SPATIAL_BENCH=1 OPENMU_SPATIAL_SECONDS=${OPENMU_SPATIAL_SECONDS:-6}
for v in base candidate; do
  dotnet build "$scratch/$v/$fixture/MUnique.OpenMU.Tests.csproj" -c Release -p:ci=true -p:NuGetAudit=false > "$out/$v-build.log"
done
for entry in base:1 candidate:1 candidate:2 base:2 base:3 candidate:3; do
  v=${entry%:*}; round=${entry#*:}
  echo "$v run $round"
  # On Linux, set OPENMU_SPATIAL_CPUS=0-3 to pin both sides to the same available CPUs.
  cmd=(dotnet vstest "$scratch/$v/$fixture/bin/Release/MUnique.OpenMU.Tests.dll" --TestCaseFilter:FullyQualifiedName~SpatialLoadBenchmark.DenseMapAsync '--Logger:console;verbosity=normal')
  if [[ -n "${OPENMU_SPATIAL_CPUS:-}" ]]; then cmd=(taskset -c "$OPENMU_SPATIAL_CPUS" "${cmd[@]}"); fi
  "${cmd[@]}" | tee "$out/$v-$round.log"
done
