#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")"
# Keep the Director-required shared runtime and multimedia features for now.
# No other engines or their detection tables are built.
./configure --disable-all-engines --enable-engine-static=director \
  --disable-detection-full --enable-gif --disable-mikmod \
  --disable-cloud --disable-libcurl --disable-eventrecorder --disable-tts \
  --disable-mt32emu --disable-lua --disable-nuked-opl --disable-discord \
  --enable-optimizations
make -j"${JOBS:-$(getconf _NPROCESSORS_ONLN)}" EXECUTABLE=JOTOFix
