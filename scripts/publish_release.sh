#!/usr/bin/env bash
# Создаёт (или обновляет) GitHub Release v1.0.0 и загружает артефакты.
#
# Токен берётся из git credential store — отдельный GITHUB_TOKEN не нужен:
#   printf 'protocol=https\nhost=github.com\n\n' | git credential fill
#
# Использование:
#   ./scripts/publish_release.sh [asset1.zip] [asset2.exe] ...
#   DRAFT=0 ./scripts/publish_release.sh ...   # опубликовать вместо черновика
set -euo pipefail

REPO="KELs-truepunk/grdecl_to_obj"
TAG="${TAG:-v1.0.0}"
TITLE="${TITLE:-GRDECL 1.0.0 - Petrel 2018 plugin}"
DRAFT="${DRAFT:-1}"

ROOT="$(git rev-parse --show-toplevel)"
cd "$ROOT"

creds="$(printf 'protocol=https\nhost=github.com\n\n' | git credential fill)"
user="$(printf '%s\n' "$creds" | awk -F= '$1 == "username" { print $2; exit }')"
token="$(printf '%s\n' "$creds" | awk -F= '$1 == "password" { print $2; exit }')"
if [[ -z "$user" || -z "$token" ]]; then
    echo "no GitHub credentials in git credential store" >&2
    exit 1
fi

api() {
    curl -sS -f -u "$user:$token" \
        -H 'Accept: application/vnd.github+json' \
        -H 'X-GitHub-Api-Version: 2022-11-28' "$@"
}

if ! git rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then
    git tag -a "$TAG" -m "$TITLE"
fi
git push -q origin "$TAG"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

code="$(curl -sS -o "$tmp/releases.json" -w '%{http_code}' -u "$user:$token" \
    -H 'Accept: application/vnd.github+json' \
    "https://api.github.com/repos/$REPO/releases?per_page=100")"
if [[ "$code" != "200" ]]; then
    echo "GitHub API returned HTTP $code" >&2
    cat "$tmp/releases.json" >&2
    exit 1
fi

# Черновики не всегда отдаются через /releases/tags/{tag}, поэтому ищем в списке.
existing="$(jq -c --arg tag "$TAG" '[.[] | select(.tag_name == $tag)][0] // empty' \
    "$tmp/releases.json")"
if [[ -z "$existing" ]]; then
    payload="$(jq -n --arg tag "$TAG" --arg name "$TITLE" \
        --rawfile body RELEASE_NOTES.md \
        '{tag_name: $tag, name: $name, body: $body, draft: true, prerelease: false}')"
    api -X POST -d "$payload" \
        "https://api.github.com/repos/$REPO/releases" > "$tmp/release.json"
else
    printf '%s\n' "$existing" > "$tmp/release.json"
fi

release_id="$(jq -r '.id' "$tmp/release.json")"
upload_url="$(jq -r '.upload_url' "$tmp/release.json")"
upload_url="${upload_url%%\{*}"

for asset in "$@"; do
    [[ -f "$asset" ]] || { echo "missing asset: $asset" >&2; exit 1; }
    name="$(basename "$asset")"
    encoded="$(jq -nr --arg n "$name" '$n | @uri')"
    echo "uploading $name"
    curl -sS -f -u "$user:$token" \
        -H 'Content-Type: application/octet-stream' \
        --data-binary "@$asset" "${upload_url}?name=${encoded}" > /dev/null
done

if [[ "$DRAFT" == "0" ]]; then
    api -X PATCH -d '{"draft": false}' \
        "https://api.github.com/repos/$REPO/releases/$release_id" > /dev/null
    echo "published: https://github.com/$REPO/releases/tag/$TAG"
else
    echo "draft ready: https://github.com/$REPO/releases/tag/$TAG"
fi
