#!/usr/bin/env bash
# Download a pinned native MediaPipe library and its matching public headers.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ "$(uname -s)" != Linux || "$(uname -m)" != x86_64 ]]; then
    echo "This bootstrap supports Linux x86_64 only." >&2
    exit 1
fi
for command in curl unzip sha256sum; do
    command -v "$command" >/dev/null || { echo "Missing tool: $command" >&2; exit 1; }
done
version=0.10.32
root="$PWD/third_party/mediapipe"
wheel_url="https://files.pythonhosted.org/packages/e3/98/00cd8b2dcb563f2298655633e6611a791b2c1a7df1dae064b2b96084f1bf/mediapipe-0.10.32-py3-none-manylinux_2_28_x86_64.whl"
wheel_sha="4b0941fbbbce41862f13cb1850c4878c13dbc62cd5e81e74880051b7a20ce3b6"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
download() { curl --fail --location --retry 3 --silent --show-error "$1" -o "$2"; }
mkdir -p "$root" models
if [[ ! -f "$root/.version" || "$(cat "$root/.version")" != "$version" || ! -s "$root/mediapipe/tasks/c/libmediapipe.so" || ! -s "$root/include/mediapipe/tasks/c/vision/hand_landmarker/hand_landmarker.h" ]]; then
    echo "Downloading MediaPipe $version native library..."
    download "$wheel_url" "$tmp/mediapipe.whl"
    printf '%s  %s\n' "$wheel_sha" "$tmp/mediapipe.whl" | sha256sum -c -
    mkdir -p "$tmp/sdk"
    # Preserve the wheel layout and any bundled shared dependencies.
    unzip -q "$tmp/mediapipe.whl" 'mediapipe/tasks/c/*' -d "$tmp/sdk"
    unzip -Z1 "$tmp/mediapipe.whl" > "$tmp/members"
    if grep -q '^mediapipe.libs/' "$tmp/members"; then
        unzip -q "$tmp/mediapipe.whl" 'mediapipe.libs/*' -d "$tmp/sdk"
    fi
    test -s "$tmp/sdk/mediapipe/tasks/c/libmediapipe.so"
    base="https://raw.githubusercontent.com/google-ai-edge/mediapipe/v$version"
    headers=(
        core/base_options.h core/common.h core/mp_status.h
        vision/core/image.h
        vision/hand_landmarker/hand_landmarker.h
        vision/hand_landmarker/hand_landmarker_result.h
        components/containers/category.h components/containers/landmark.h
    )
    for header in "${headers[@]}"; do
        path="mediapipe/tasks/c/$header"
        mkdir -p "$tmp/sdk/include/$(dirname "$path")"
        download "$base/$path" "$tmp/sdk/include/$path"
    done
    download "$base/LICENSE" "$tmp/sdk/LICENSE"
    cp -a "$tmp/sdk/." "$root/"
    printf '%s\n' "$version" > "$root/.version"
fi
if [[ ! -s models/hand_landmarker.task ]]; then
    echo "Downloading the official Hand Landmarker model..."
    download "https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task" "$tmp/hand_landmarker.task"
    unzip -tq "$tmp/hand_landmarker.task"
    mv "$tmp/hand_landmarker.task" models/hand_landmarker.task
fi
echo "MediaPipe ready. Configure with CMake and build WGR."
