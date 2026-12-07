#pragma once
#include <stdint.h>
struct SerialStub { void println(const char*) {} };
static SerialStub Serial;
