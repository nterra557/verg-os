#!/bin/bash
# Fetches the search model into model/, where the package build expects it.
#
#   fetch-model.sh             the pinned revision, checked
#   fetch-model.sh REVISION    pins another one ("main" for the newest)
#
# Commit what it writes. Pinning compares the model with the SHA-256 Hugging
# Face lists for it, and from then on every build compares it with ours.
set -euo pipefail
mkdir -p "$(dirname "$0")/../model"
cd "$(dirname "$0")/../model"
name=Xenova/all-MiniLM-L6-v2
site=https://huggingface.co
revision=$(cat REVISION 2>/dev/null || true)
get() { curl -fsSL --retry 3 "$@"; }

if [ $# -gt 0 ]; then
    revision=$(get "$site/api/models/$name/revision/$1" | python3 -I -c 'import json, sys; print(json.load(sys.stdin)["sha"])')
elif [ -z "$revision" ]; then
    echo "No revision is pinned yet. Run: $0 main" >&2
    exit 1
fi
get -o model_quantized.onnx.part "$site/$name/resolve/$revision/onnx/model_quantized.onnx"
get -o vocab.txt.part "$site/$name/resolve/$revision/vocab.txt"

# Known without asking: the vocabulary is BERT's own, unchanged since 2018.
vocab=07eced375cec144d27c900241f3e339478dec958f92fddbc551f295c992038a3
if [ $# -gt 0 ]; then
    model=$(get "$site/api/models/$name/tree/$revision/onnx" | python3 -I -c '
import json, sys
print(next(f["lfs"]["oid"] for f in json.load(sys.stdin) if f["path"] == "onnx/model_quantized.onnx"))')
else
    model=$(sed -n 's/  model_quantized.onnx$//p' SHA256SUMS)
fi
echo "$model  model_quantized.onnx.part
$vocab  vocab.txt.part" | sha256sum -c -
mv model_quantized.onnx.part model_quantized.onnx
mv vocab.txt.part vocab.txt
echo "$revision" > REVISION
echo "$model  model_quantized.onnx
$vocab  vocab.txt" > SHA256SUMS
echo "$name at $revision"
