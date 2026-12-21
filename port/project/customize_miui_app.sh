#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
set -eu
test "$1" = miuisystem || exit 0
test -d "$2/assets/device_features"
cp timelm.xml "$2/assets/device_features/timelm.xml"
