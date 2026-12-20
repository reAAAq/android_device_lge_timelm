/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "wire.h"
int execute(const struct command *, const uint8_t *, uint8_t *, struct answer *);
void finish_session(void);
