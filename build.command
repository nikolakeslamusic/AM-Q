#!/bin/bash
# AMK EQ - otomatik kurulum ve derleme betigi (macOS)
# (.nosync klasorleri iCloud Drive senkronizasyonunun disinda kalir)
cd "$(dirname "$0")" || exit 1
ROOT="$(pwd)"
LOG="$ROOT/build_log.txt"
STATUS="$ROOT/build_status.txt"
exec > >(tee "$LOG") 2>&1
echo "RUNNING" > "$STATUS"

fail() { echo "FAILED: $1"; echo "FAILED: $1" > "$STATUS"; exit 1; }



# X) Istege bagli: Newfangled Saturate dosyalarini Cop Kutusu'na tasi (marker: .do_cleanup) - build yapmaz
if [ -f "$ROOT/.do_cleanup" ]; then
  CL="$ROOT/cleanup_log.txt"; : > "$CL"
  LIST=$(find "/Library/Audio/Plug-Ins" "/Library/Application Support/Avid/Audio/Plug-Ins" "$HOME/Library/Audio/Plug-Ins" \
          -maxdepth 2 \( -iname "Saturate.*" -o -iname "*Newfangled*Saturate*" \) -prune 2>/dev/null)
  echo "BULUNANLAR:" >> "$CL"; echo "$LIST" >> "$CL"
  if [ -n "$LIST" ]; then
    CMD=""
    while IFS= read -r f; do CMD="$CMD mv \\\"$f\\\" \\\"$HOME/.Trash/\\\";"; done <<< "$LIST"
    osascript -e "do shell script \"$CMD true\" with administrator privileges" >> "$CL" 2>&1 && echo "COPE_TASINDI" >> "$CL"
  fi
  rm -f "$ROOT/.do_cleanup"
  echo "CLEANUP_END" >> "$CL"
  exit 0
fi

# 0b) Tek seferlik: installer'in /Library'ye koydugu eski kopyalari sil (yonetici sifresi sorar)
if [ ! -f "$ROOT/.sys_removed" ]; then
  osascript -e 'do shell script "rm -rf \"/Library/Audio/Plug-Ins/VST3/AMK EQ.vst3\" \"/Library/Audio/Plug-Ins/Components/AMK EQ.component\"; pkgutil --forget com.nkaudio.amkeq.vst3; pkgutil --forget com.nkaudio.amkeq.au; true" with administrator privileges' \
    && touch "$ROOT/.sys_removed"
  ls "/Library/Audio/Plug-Ins/VST3/" "/Library/Audio/Plug-Ins/Components/" > "$ROOT/sys_plugins.txt" 2>&1
fi

# 0) Tek seferlik: rtk (Rust Token Killer) + genel Claude kurallari
if [ ! -f "$ROOT/.rtk_done2" ]; then
  echo "=== rtk kurulumu ==="
  export PATH="/opt/homebrew/bin:/usr/local/bin:$HOME/.local/bin:$PATH"
  if ! rtk gain >/dev/null 2>&1; then
    if command -v brew >/dev/null; then brew install rtk; else curl -fsSL https://raw.githubusercontent.com/rtk-ai/rtk/refs/heads/master/install.sh | sh; fi
  fi
  export PATH="$HOME/.local/bin:$PATH"
  rtk --version; rtk gain | head -3
  rtk init -g --auto-patch 2>&1 | tail -5
  mkdir -p "$HOME/.claude"
  grep -q "Karpathy guidelines" "$HOME/.claude/CLAUDE.md" 2>/dev/null || cat "$ROOT/CLAUDE.md" >> "$HOME/.claude/CLAUDE.md"
  echo "rtk: $(rtk --version 2>&1)" > "$ROOT/rtk_status.txt"
  rtk init --show >> "$ROOT/rtk_status.txt" 2>&1
  touch "$ROOT/.rtk_done2"
fi

echo "=== AM-Q build $(date) ==="
echo "macOS: $(sw_vers -productVersion)  arch: $(uname -m)"

# 1) Xcode Command Line Tools
if ! xcrun --find clang >/dev/null 2>&1; then
  echo "Xcode Command Line Tools kuruluyor..."
  echo "WAITING_CLT" > "$STATUS"
  xcode-select --install
  until xcrun --find clang >/dev/null 2>&1; do sleep 10; echo "CLT bekleniyor..."; done
  echo "RUNNING" > "$STATUS"
fi
echo "clang: $(xcrun --find clang)"

# 2) CMake
CMAKE="$(command -v cmake || true)"
for c in /opt/homebrew/bin/cmake /usr/local/bin/cmake /Applications/CMake.app/Contents/bin/cmake "$ROOT/Tools.nosync/cmake/CMake.app/Contents/bin/cmake"; do
  if [ -z "$CMAKE" ] && [ -x "$c" ]; then CMAKE="$c"; fi
done
if [ -z "$CMAKE" ]; then
  echo "CMake indiriliyor..."
  mkdir -p "$ROOT/Tools.nosync" && cd "$ROOT/Tools.nosync" || fail "Tools dir"
  curl -L --fail -o cmake.tar.gz "https://github.com/Kitware/CMake/releases/download/v3.30.5/cmake-3.30.5-macos-universal.tar.gz" || fail "CMake download"
  tar xzf cmake.tar.gz || fail "CMake extract"
  rm -rf cmake && mv cmake-3.30.5-macos-universal cmake && rm -f cmake.tar.gz
  xattr -dr com.apple.quarantine cmake 2>/dev/null
  cd "$ROOT"
  CMAKE="$ROOT/Tools.nosync/cmake/CMake.app/Contents/bin/cmake"
fi
echo "cmake: $CMAKE ($("$CMAKE" --version | head -1))"

# 3) JUCE
if [ ! -f "$ROOT/ThirdParty.nosync/JUCE/CMakeLists.txt" ]; then
  echo "JUCE indiriliyor..."
  mkdir -p "$ROOT/ThirdParty.nosync" && cd "$ROOT/ThirdParty.nosync" || fail "ThirdParty dir"
  curl -L --fail -o juce.zip "https://github.com/juce-framework/JUCE/archive/refs/heads/master.zip" || fail "JUCE download"
  rm -rf JUCE JUCE-master
  unzip -q juce.zip || fail "JUCE unzip"
  mv JUCE-master JUCE && rm -f juce.zip
  cd "$ROOT"
fi

# 4) Configure + build
ARCH="arm64;x86_64"   # Universal: Apple Silicon + Intel
"$CMAKE" -S "$ROOT" -B "$ROOT/build.nosync" -G "Unix Makefiles" -DSTRUCTQ_JUCE_DIR="$ROOT/ThirdParty.nosync/JUCE" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$ARCH" || fail "configure"
"$CMAKE" --build "$ROOT/build.nosync" --config Release -j"$(sysctl -n hw.ncpu)" 2>&1 | grep -v "^\[ *[0-9]*%\] Building" ; BUILD_RC=${PIPESTATUS[0]}
[ "$BUILD_RC" -eq 0 ] || fail "build"

# 5) Kopyala + imzala
NAME="AM-Q"
ART="$ROOT/build.nosync/StructQ_artefacts/Release"
[ -d "$ART/VST3/$NAME.vst3" ] || ART="$ROOT/build.nosync/StructQ_artefacts"
# eski StructQ paketleri + iCloud kopyalari
rm -rf "$ROOT/StructQ.vst3" "$ROOT/StructQ.component" "$ROOT"/StructQ\ [0-9]*.vst3 "$ROOT"/StructQ\ [0-9]*.component
rm -rf "$ROOT/$NAME.vst3" "$ROOT/$NAME.component" "$ROOT/$NAME "[0-9]*.vst3 "$ROOT/$NAME "[0-9]*.component
cp -R "$ART/VST3/$NAME.vst3" "$ROOT/" || fail "copy vst3"
cp -R "$ART/AU/$NAME.component" "$ROOT/" || fail "copy au"
codesign --force --deep -s - "$ROOT/$NAME.vst3"
codesign --force --deep -s - "$ROOT/$NAME.component"

# 6) Kullanici eklenti klasorlerine kur + AU dogrulama (INSTALL=0: sadece masaustu klasoru)
INSTALL=1
if [ "$INSTALL" = "1" ]; then
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components"
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/StructQ.vst3" "$HOME/Library/Audio/Plug-Ins/Components/StructQ.component"
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/$NAME.vst3" "$HOME/Library/Audio/Plug-Ins/Components/$NAME.component"
# eski ad (1.0.0)
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/AMK EQ.vst3" "$HOME/Library/Audio/Plug-Ins/Components/AMK EQ.component" "$ROOT/AMK EQ.vst3" "$ROOT/AMK EQ.component"
cp -R "$ROOT/$NAME.vst3" "$HOME/Library/Audio/Plug-Ins/VST3/"
cp -R "$ROOT/$NAME.component" "$HOME/Library/Audio/Plug-Ins/Components/"
killall -9 AudioComponentRegistrar 2>/dev/null
sleep 2
echo "=== auval ==="
auval -v aufx Stq4 Nkau > "$ROOT/auval_log.txt" 2>&1
AUV=$?
tail -5 "$ROOT/auval_log.txt"
echo "auval exit: $AUV"
else
  AUV=skip
fi


# 7) macOS installer (.pkg): VST3 + AU -> /Library/Audio/Plug-Ins (MAKE_PKG=1 ile)
MAKE_PKG=1
if [ "$MAKE_PKG" = "1" ]; then
INST="$ROOT/Installer"; W="$(mktemp -d)"   # outside iCloud, whose attributes break the signature
mkdir -p "$INST" "$W/vst3" "$W/au"
cp -R "$ROOT/$NAME.vst3" "$W/vst3/"; cp -R "$ROOT/$NAME.component" "$W/au/"
for p in "$W/vst3/$NAME.vst3" "$W/au/$NAME.component"; do
  xattr -cr "$p"; codesign --force --deep -s - "$p" && codesign --verify --deep --strict "$p" || fail "sign pkg"
done
for k in vst3 au; do
  pkgbuild --analyze --root "$W/$k" "$W/$k.plist" >/dev/null
  plutil -replace 0.BundleIsRelocatable -bool NO "$W/$k.plist"
done
pkgbuild --root "$W/vst3" --component-plist "$W/vst3.plist" --identifier com.nkaudio.amq.vst3 --version 1.1.0 --install-location "/Library/Audio/Plug-Ins/VST3" "$W/vst3.pkg" || fail "pkg vst3"
pkgbuild --root "$W/au" --component-plist "$W/au.plist" --identifier com.nkaudio.amq.au --version 1.1.0 --install-location "/Library/Audio/Plug-Ins/Components" "$W/au.pkg" || fail "pkg au"
productbuild --package "$W/vst3.pkg" --package "$W/au.pkg" "$INST/AM-Q 1.1.0 macOS Installer.pkg" || fail "productbuild"
rm -rf "$W"
fi

echo "SUCCESS (auval=$AUV)" > "$STATUS"

# 8) Tek seferlik: GitHub'a yayinla (repo + macOS installer release; Windows .exe'yi GitHub Actions uretir)
if [ ! -f "$ROOT/.gh_done" ]; then
  export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
  GHLOG="$ROOT/gh_log.txt"; : > "$GHLOG"
  command -v gh >/dev/null || brew install gh >> "$GHLOG" 2>&1
  if ! gh auth status >/dev/null 2>&1; then
    echo "GITHUB_LOGIN_START" >> "$GHLOG"
    gh auth login -h github.com -p https --web --clipboard < /dev/null >> "$GHLOG" 2>&1
  fi
  if gh auth status >> "$GHLOG" 2>&1; then
    gh auth setup-git >> "$GHLOG" 2>&1
    LOGIN=$(gh api user -q .login)
    [ -f "$ROOT/LICENSE" ] || curl -fsSL https://www.gnu.org/licenses/agpl-3.0.txt -o "$ROOT/LICENSE"
    cd "$ROOT"
    [ -d .git ] || git init -b main >> "$GHLOG" 2>&1
    git config user.name "$LOGIN"; git config user.email "$LOGIN@users.noreply.github.com"
    mkdir -p .github/workflows && cp ci/github-build.yml .github/workflows/build.yml
    git add -A >> "$GHLOG" 2>&1
    git commit -q -m "AMK EQ 1.0" >> "$GHLOG" 2>&1
    if git remote get-url origin >/dev/null 2>&1; then
      git push -u origin main >> "$GHLOG" 2>&1
    else
      gh repo create AMK-EQ --public --source . --remote origin --push \
        --description "Free open-source EQ (VST3/AU) with digital + analog console modes. Vibe coded with AI." >> "$GHLOG" 2>&1
    fi
    gh release create v1.0.0 "$ROOT/Installer/AMK EQ 1.0 macOS Installer.pkg" --title "AMK EQ 1.0" \
      --notes "macOS installer (VST3 + AU, universal) attached. The Windows installer (.exe) is built by GitHub Actions and attached here automatically in a few minutes." >> "$GHLOG" 2>&1
    echo "GH_DONE https://github.com/$LOGIN/AMK-EQ" >> "$GHLOG"
    touch "$ROOT/.gh_done"
  else
    echo "GH_AUTH_FAILED" >> "$GHLOG"
  fi
fi


# 9) Tek seferlik: workflow izni ile push + release
if [ ! -f "$ROOT/.gh_done2" ]; then
  export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
  GHLOG="$ROOT/gh_log2.txt"; : > "$GHLOG"
  cd "$ROOT"
  echo "GITHUB_REFRESH_START" >> "$GHLOG"
  gh auth refresh -h github.com -s workflow --clipboard < /dev/null >> "$GHLOG" 2>&1
  gh auth status >> "$GHLOG" 2>&1
  git push -u origin main >> "$GHLOG" 2>&1 && \
  gh release create v1.0.0 "$ROOT/Installer/AMK EQ 1.0 macOS Installer.pkg" --title "AMK EQ 1.0" \
    --notes "macOS installer (VST3 + AU, universal) attached. The Windows installer (.exe) is built by GitHub Actions and attached here automatically in a few minutes." >> "$GHLOG" 2>&1 && \
  touch "$ROOT/.gh_done2"
  echo "GH2_END" >> "$GHLOG"
fi


# 10) Tek seferlik: v1.0.1 (AM-Q) GitHub'a yayinla
if [ ! -f "$ROOT/.gh_done3" ] && [ ! -f "$ROOT/.hold_publish" ]; then
  export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
  GHLOG="$ROOT/gh_log3.txt"; : > "$GHLOG"
  cd "$ROOT"
  mkdir -p .github/workflows && cp ci/github-build.yml .github/workflows/build.yml
  git add -A >> "$GHLOG" 2>&1
  git commit -q -m "AM-Q 1.0.1: rename (AMK EQ -> AM-Q), header logo/tagline/mode plate" >> "$GHLOG" 2>&1
  gh repo rename AM-Q --yes >> "$GHLOG" 2>&1
  LOGIN=$(gh api user -q .login)
  git remote set-url origin "https://github.com/$LOGIN/AM-Q.git"
  gh repo edit "$LOGIN/AM-Q" --description "AM-Q: free open-source EQ (VST3/AU) with digital + analog console modes. Vibe coded with AI." >> "$GHLOG" 2>&1
  git push origin main >> "$GHLOG" 2>&1 && \
  gh release create v1.0.1 "$ROOT/Installer/AM-Q 1.0.1 macOS Installer.pkg" --repo "$LOGIN/AM-Q" --title "AM-Q 1.0.1" \
    --notes "Renamed from AMK EQ to AM-Q. New header (logo, tagline, version, current mode plate). macOS installer (VST3 + AU, universal) attached; the Windows installer (.exe) is built by GitHub Actions and attached automatically in a few minutes. Installing 1.0.1 removes the old 'AMK EQ' plugin files." >> "$GHLOG" 2>&1 && \
  touch "$ROOT/.gh_done3"
  echo "GH3_END https://github.com/$LOGIN/AM-Q" >> "$GHLOG"
fi


# 11) Tek seferlik: v1.0.2 GitHub'a yayinla
if [ ! -f "$ROOT/.gh_done4" ]; then
  export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
  GHLOG="$ROOT/gh_log4.txt"; : > "$GHLOG"
  cd "$ROOT"
  mkdir -p .github/workflows && cp ci/github-build.yml .github/workflows/build.yml
  git add -A >> "$GHLOG" 2>&1
  git commit -q -m "AM-Q 1.0.2: safety watchdog (NaN/Inf guard, reset on stop), dynamic range arrow, undo fixes, level-matched analog colour" >> "$GHLOG" 2>&1
  LOGIN=$(gh api user -q .login)
  git push origin main >> "$GHLOG" 2>&1 && \
  gh release create v1.0.2 "$ROOT/Installer/AM-Q 1.0.2 macOS Installer.pkg" --repo "$LOGIN/AM-Q" --title "AM-Q 1.0.2" \
    --notes "Safety: output NaN/Inf guard, DSP state reset on host stop/reset, self-sustaining output watchdog, tail length reported. Dynamic EQ: Pro-Q style draggable range arrow. Undo: wheel/knob moves are one step per control. Analog EQ colour level-matched at every input level; DC blocker at 2 Hz. macOS installer (VST3 + AU, universal) attached; the Windows installer (.exe) is built by GitHub Actions and attached automatically in a few minutes." >> "$GHLOG" 2>&1 && \
  touch "$ROOT/.gh_done4"
  echo "GH4_END https://github.com/$LOGIN/AM-Q" >> "$GHLOG"
fi

echo "=== BITTI ==="
