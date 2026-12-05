#!/usr/bin/env bash
# GitHub-hosted Linux runners. An HTTP/403 or stale mirror must not silently
# skip the A/B render. Either verify the official bytes or use Debian's signed
# Blender package and verify execution reports exactly the same Blender version.
set -euo pipefail
: "${RUNNER_TEMP:?}" "${GITHUB_PATH:?}" "${GITHUB_ENV:?}"
target="$RUNNER_TEMP/mu-hd-blender"
mkdir -p "$target"
if command -v blender >/dev/null && [[ "$(blender --version | sed -n '1p')" == 'Blender 4.3.2' ]]; then
    ln -sf "$(command -v blender)" "$target/blender"
else
    file=blender-4.3.2-linux-x64.tar.xz
    checksum=4da1c956673c0485e63054e563ee69198cc8f80d8157dd7592dffc8a6a5592e6
    ok=false
    for url in \
        https://download.blender.org/release \
        https://mirror.blender.org/release \
        https://mirrors.ocf.berkeley.edu/blender/release \
        https://mirror.clarkson.edu/blender/release \
        https://ftp.nluug.nl/graphics/blender/release
    do
        if curl --proto '=https' --tlsv1.2 --fail --location --silent --show-error \
              --connect-timeout 8 --max-time 150 -o "$target/archive.part" "$url/Blender4.3/$file" &&
           printf '%s  %s\n' "$checksum" "$target/archive.part" | sha256sum --check --strict
        then
            tar -xJf "$target/archive.part" -C "$target"
            ln -sf "$target/blender-4.3.2-linux-x64/blender" "$target/blender"
            ok=true
            break
        fi
    done
    if [[ "$ok" != true ]]; then
        # Same OS family/version tested on the cloud worker. Don't trust an
        # arbitrary installer, an unverified tarball or a different Blender.
        docker build --tag mu-hd-ci-blender:4.3.2 - <<'DOCKER'
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends blender \
 && test "$(blender --version | sed -n '1p')" = "Blender 4.3.2" \
 && rm -rf /var/lib/apt/lists/*
DOCKER
        scratch="$RUNNER_TEMP/mu-hd-fixture-tmp"
        mkdir -p "$scratch"
        printf 'TMPDIR=%s\n' "$scratch" >> "$GITHUB_ENV"
        export TMPDIR="$scratch"
        cat > "$target/blender" <<'CALL_BLENDER'
#!/usr/bin/env bash
set -euo pipefail
: "${GITHUB_WORKSPACE:?}" "${TMPDIR:?}"
# No credentials, network, or full-checkout access. Only CPU scripts and the
# current job's test images/fixtures are shared with the render process.
docker run --rm --network none --cap-drop ALL --security-opt=no-new-privileges \
  --user "$(id -u):$(id -g)" \
  -e "HOME=$TMPDIR" -e "TMPDIR=$TMPDIR" -e PYTHONDONTWRITEBYTECODE=1 \
  -v "$GITHUB_WORKSPACE/tools/hd-remaster:$GITHUB_WORKSPACE/tools/hd-remaster:ro" \
  -v "$TMPDIR:$TMPDIR:rw" -w "$GITHUB_WORKSPACE" mu-hd-ci-blender:4.3.2 blender "$@"
CALL_BLENDER
        chmod 755 "$target/blender"
    fi
fi
test "$("$target/blender" --version | sed -n '1p')" = 'Blender 4.3.2'
printf '%s\n' "$target" >> "$GITHUB_PATH"
