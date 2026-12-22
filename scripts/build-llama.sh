#!/bin/sh
# Build a pinned llama.cpp runtime with Vulkan offload and a portable CPU path.
# LLAMA_VULKAN=OFF builds just the CPU backend.
set -eu
REPO_ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
OUT="$REPO_ROOT/build-linux/llama"
SRC="${LLAMA_SRC:-${XDG_CACHE_HOME:-$HOME/.cache}/fifi-os/llama-src}"
BUILD="${LLAMA_BUILD_DIR:-$REPO_ROOT/build-linux/llama-build}"
REF="${LLAMA_REF:-71cc0a444e7dd81c600c660a3a863158bc7e2ddf}"
REPO="${LLAMA_REPO:-https://github.com/ggml-org/llama.cpp}"
VULKAN="${LLAMA_VULKAN:-ON}"
case "$REF" in *[!0-9a-fA-F]*|"") echo "LLAMA_REF must be a full commit hash" >&2; exit 1;; esac
[ "${#REF}" = 40 ] || { echo "LLAMA_REF must be a full commit hash" >&2; exit 1; }
command -v cmake >/dev/null
command -v git >/dev/null
if [ ! -d "$SRC/.git" ]; then
    mkdir -p "$SRC"
    git -C "$SRC" init
    git -C "$SRC" remote add origin "$REPO"
fi
[ -z "$(git -C "$SRC" status --porcelain --untracked-files=no)" ] || {
    echo "The llama.cpp source has local changes: $SRC" >&2; exit 1;
}
git -C "$SRC" cat-file -e "$REF^{commit}" 2>/dev/null ||
    git -C "$SRC" fetch --depth 1 origin "$REF"
git -C "$SRC" checkout --detach "$REF"
echo "[llama] configuring pinned runtime ($REF, Vulkan=$VULKAN)"
# Raptor Lake has AVX2/FMA/F16C but no AVX-512. Never inherit -march=native
# from the development PC.
cmake -S "$SRC" -B "$BUILD" \
    -DGGML_NATIVE=OFF -DGGML_AVX=ON -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON \
    -DGGML_AVX512=OFF -DGGML_VULKAN="$VULKAN" \
    -DLLAMA_OPENSSL=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release \
    -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=ON
cmake --build "$BUILD" -j"${FIFI_BUILD_JOBS:-8}" --target llama-cli llama-server
mkdir -p "$OUT/licenses"
cp "$BUILD/bin/llama-cli" "$OUT/llama-cli"
cp "$BUILD/bin/llama-server" "$OUT/llama-server"
printf 'llama.cpp=%s\nvulkan=%s\ncpu=AVX2,FMA,F16C\n' "$REF" "$VULKAN" > "$OUT/build-info"
cp "$SRC/LICENSE" "$OUT/licenses/llama.cpp.txt"
for dep in shaderc spirv-tools spirv-headers glslang; do
    for license in "$BUILD/vk-shaderc/_deps/$dep-src"/LICENSE*; do
        [ -f "$license" ] || continue
        cp "$license" "$OUT/licenses/$dep-$(basename "$license").txt"
    done
done
echo "[llama] runtime ready: $OUT"
