#!/usr/bin/env bash
# Makes the fixed 5-lesson Hindi sample: JSON + WAV files per lesson.
# Needs: the sherpa build of podclass-cli, a configured .env (your own key), espeak-ng,
# and the 54-voice Kokoro package (see backend/.env.example).
# Usage: ./run-sample.sh <path-to-podclass-cli> <env-file> [out-folder]
set -euo pipefail
cli="${1:?path to podclass-cli}"; env="${2:?path to .env}"; out="${3:-sample-out}"
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$out"
for f in "$here"/notes/*.txt; do
  n="$(basename "$f" .txt)"
  "$cli" --env-file "$env" lesson "$f" --language hi --level school --json --audio "$out/$n" > "$out/$n.json"
  echo "made $n"
done
