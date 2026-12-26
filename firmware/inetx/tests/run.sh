#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
# GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
# See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
# Host tests for the iNet X values and the common heater topics (no ESP32 needed). Also used by the CI.
set -euo pipefail
cd "$(dirname "$0")"
SRC=../camper_inetx
mkdir -p build
${CXX:-g++} -std=gnu++17 -Wall -Wextra -I "$SRC" -o build/inetx_test ../../alde/tests/inetx_test.cpp "$SRC/inetx_proto.cpp"
${CXX:-g++} -std=gnu++17 -Wall -Wextra -I "$SRC" -o build/combi_test combi_test.cpp "$SRC/inetx_proto.cpp"
${CXX:-g++} -std=gnu++17 -Wall -Wextra -I "$SRC" -o build/heater_test ../../_common/tests/heater_topics_test.cpp
./build/inetx_test
./build/combi_test
./build/heater_test
