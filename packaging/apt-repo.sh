#!/bin/sh
# Mirador 3D - stage an APT repository for GitHub Pages
# Copyright (C) 2026 librelifecode - SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: packaging/apt-repo.sh DEB_DIR OUT_DIR
#
# Copies every mirador-3d_*.deb found under DEB_DIR into OUT_DIR/pool and writes
# the "stable" suite (dists/stable/main/binary-<arch>/), a landing page and the
# files users need to add the repository.
#
# Environment:
#   APT_SIGNING_KEY   ASCII-armored private key used to sign Release (InRelease and
#                     Release.gpg). Without it the repository is unsigned.
#   REQUIRE_SIGNING   set to 1 to fail when APT_SIGNING_KEY is missing.
#   REPO_URL          public URL of OUT_DIR
#                     (default https://squeeb-software.github.io/mirador-3d).
set -eu

if [ $# -ne 2 ]; then
    echo "usage: $0 DEB_DIR OUT_DIR" >&2
    exit 2
fi
DEB_DIR=$1
OUT=$2
REPO_URL=${REPO_URL:-https://squeeb-software.github.io/mirador-3d}
REPO_URL=${REPO_URL%/}
SUITE=stable
COMP=main
POOL=pool/$COMP/m/mirador-3d

rm -rf "$OUT"
mkdir -p "$OUT/$POOL"
find "$DEB_DIR" -name 'mirador-3d_*.deb' -type f -exec cp -p {} "$OUT/$POOL/" \;
if ! ls "$OUT/$POOL"/*.deb >/dev/null 2>&1; then
    echo "apt-repo: no mirador-3d_*.deb found under $DEB_DIR" >&2
    exit 1
fi

cd "$OUT"

ARCHS=$(for f in "$POOL"/*.deb; do dpkg-deb -f "$f" Architecture; done | sort -u | tr '\n' ' ')
ARCHS=${ARCHS% }
for arch in $ARCHS; do
    d=dists/$SUITE/$COMP/binary-$arch
    mkdir -p "$d"
    apt-ftparchive --arch "$arch" packages pool > "$d/Packages"
    gzip -9nk "$d/Packages"
    xz -9k "$d/Packages"
done

apt-ftparchive \
    -o APT::FTPArchive::Release::Origin="Mirador 3D" \
    -o APT::FTPArchive::Release::Label="Mirador 3D" \
    -o APT::FTPArchive::Release::Suite="$SUITE" \
    -o APT::FTPArchive::Release::Codename="$SUITE" \
    -o APT::FTPArchive::Release::Architectures="$ARCHS" \
    -o APT::FTPArchive::Release::Components="$COMP" \
    -o APT::FTPArchive::Release::Description="Mirador 3D packages for Debian GNU/Linux" \
    release "dists/$SUITE" > "dists/$SUITE/Release.tmp"
mv "dists/$SUITE/Release.tmp" "dists/$SUITE/Release"

SIGNED=no
if [ -n "${APT_SIGNING_KEY:-}" ]; then
    GNUPGHOME=$(mktemp -d)
    export GNUPGHOME
    trap 'gpgconf --kill all >/dev/null 2>&1 || true; rm -rf "$GNUPGHOME"' EXIT
    printf '%s\n' "$APT_SIGNING_KEY" | gpg --batch --quiet --import
    FPR=$(gpg --batch --with-colons --list-secret-keys | awk -F: '/^fpr:/ { print $10; exit }')
    gpg --batch --yes --local-user "$FPR" --digest-algo SHA512 \
        --clearsign -o "dists/$SUITE/InRelease" "dists/$SUITE/Release"
    gpg --batch --yes --local-user "$FPR" --digest-algo SHA512 \
        --armor --detach-sign -o "dists/$SUITE/Release.gpg" "dists/$SUITE/Release"
    gpg --batch --export "$FPR" > mirador-3d.gpg
    gpg --batch --armor --export "$FPR" > mirador-3d.asc
    gpg --batch --verify "dists/$SUITE/InRelease" 2>/dev/null
    SIGNED=yes
    echo "apt-repo: signed with $FPR"
elif [ "${REQUIRE_SIGNING:-0}" = 1 ]; then
    echo "apt-repo: APT_SIGNING_KEY is not set" >&2
    exit 1
else
    echo "apt-repo: warning: APT_SIGNING_KEY not set, repository is unsigned" >&2
fi

if [ $SIGNED = yes ]; then
    SIGNED_BY="Signed-By: /etc/apt/keyrings/mirador-3d.gpg"
else
    SIGNED_BY="Trusted: yes"
fi
cat > mirador-3d.sources <<EOF
Types: deb
URIs: $REPO_URL
Suites: $SUITE
Components: $COMP
$SIGNED_BY
EOF

# newest version first
LATEST=$(for f in "$POOL"/*.deb; do dpkg-deb -f "$f" Version; done | sort -V -r | head -n 1)
ROWS=$(for f in "$POOL"/*.deb; do
    printf '%s\t%s\t%s\t%s\n' "$(dpkg-deb -f "$f" Version)" "$(dpkg-deb -f "$f" Architecture)" \
        "$(du -k "$f" | cut -f1)" "$(basename "$f")"
done | sort -t "$(printf '\t')" -k1,1Vr -k2,2 | awk -F'\t' -v pool="$POOL" '{
    printf "      <tr><td>%s</td><td>%s</td><td>%s KB</td><td><a href=\"%s/%s\">%s</a></td></tr>\n", $1, $2, $3, pool, $4, $4
}')

cat > index.html <<EOF
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Mirador 3D APT repository</title>
<style>
  :root { color-scheme: light dark; --fg: #1d1f21; --bg: #f6f5f2; --muted: #5f6368; --card: #fff; --line: #dcd9d2; --accent: #2f6f8f; }
  @media (prefers-color-scheme: dark) { :root { --fg: #e8e6e3; --bg: #16181a; --muted: #9aa0a6; --card: #1f2225; --line: #33373b; --accent: #7fb6d3; } }
  body { margin: 0; font: 16px/1.55 system-ui, sans-serif; color: var(--fg); background: var(--bg); }
  main { max-width: 46rem; margin: 0 auto; padding: 3rem 1.25rem 4rem; }
  h1 { font-size: 1.9rem; margin: 0 0 .25rem; }
  h2 { font-size: 1.15rem; margin: 2.25rem 0 .5rem; }
  p { margin: .5rem 0; }
  .lede { color: var(--muted); margin-bottom: 1.5rem; }
  a { color: var(--accent); }
  pre { background: var(--card); border: 1px solid var(--line); border-radius: 8px; padding: .9rem 1rem; overflow-x: auto; font-size: .87rem; line-height: 1.5; }
  code { font-family: ui-monospace, "DejaVu Sans Mono", monospace; }
  table { width: 100%; border-collapse: collapse; font-size: .92rem; }
  th, td { text-align: left; padding: .45rem .5rem; border-bottom: 1px solid var(--line); }
  th { color: var(--muted); font-weight: 600; }
  td:nth-child(3) { font-variant-numeric: tabular-nums; }
  footer { margin-top: 3rem; color: var(--muted); font-size: .85rem; }
</style>
</head>
<body>
<main>
  <h1>Mirador 3D</h1>
  <p class="lede">APT repository for the fractal landscape studio and raytracer. Latest version: <strong>$LATEST</strong>. Debian 13 &ldquo;trixie&rdquo; or newer, architectures: $ARCHS.</p>

  <h2>Install</h2>
EOF
if [ $SIGNED = yes ]; then
cat >> index.html <<EOF
<pre><code>sudo install -d -m 0755 /etc/apt/keyrings
curl -fsSL $REPO_URL/mirador-3d.gpg | sudo tee /etc/apt/keyrings/mirador-3d.gpg &gt; /dev/null
sudo curl -fsSLo /etc/apt/sources.list.d/mirador-3d.sources $REPO_URL/mirador-3d.sources
sudo apt update
sudo apt install mirador-3d</code></pre>
  <p>Updates then arrive with the rest of the system through <code>sudo apt upgrade</code>.
  The repository is signed with the key in <a href="mirador-3d.asc">mirador-3d.asc</a>.</p>
EOF
else
cat >> index.html <<EOF
<pre><code>sudo curl -fsSLo /etc/apt/sources.list.d/mirador-3d.sources $REPO_URL/mirador-3d.sources
sudo apt update
sudo apt install mirador-3d</code></pre>
EOF
fi
cat >> index.html <<EOF

  <h2>Or download a package</h2>
  <p>Install a single file with <code>sudo apt install ./mirador-3d_${LATEST}_amd64.deb</code> (no automatic updates).</p>
  <table>
    <thead><tr><th>Version</th><th>Arch</th><th>Size</th><th>File</th></tr></thead>
    <tbody>
$ROWS
    </tbody>
  </table>

  <h2>Remove</h2>
<pre><code>sudo apt remove mirador-3d
sudo rm /etc/apt/sources.list.d/mirador-3d.sources /etc/apt/keyrings/mirador-3d.gpg</code></pre>

  <footer>Source code and release notes: <a href="https://github.com/Squeeb-Software/mirador-3d">github.com/Squeeb-Software/mirador-3d</a>. Mirador 3D is free software under the GNU GPL version 3 or later.</footer>
</main>
</body>
</html>
EOF

touch .nojekyll
echo "apt-repo: $(ls "$POOL" | wc -l) package(s), architectures: $ARCHS, signed: $SIGNED"
