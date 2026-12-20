#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# PatchROM copies bundled third-party APKs even with include_thirdpart_app=false.
set -eu
test "$1" = "$PWD"
rm -rf out/target_files/DATA/preinstall_apps
mkdir -p out/target_files/DATA/preinstall_apps
