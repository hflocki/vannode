// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once

// Counts the erase operations of the internal flash. While a sector is erased the PSRAM with the
// frame buffer is not readable, the picture jumps. Something that erases all the time also wears
// the flash out, so the event log names the partition and the task behind it.
namespace flashmon {

void begin();   // early in setup(), before the tasks start
void loop();

}  // namespace flashmon
