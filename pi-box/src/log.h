// Log lines go to stderr, which systemd keeps in the journal.
#pragma once
#include <stdio.h>

#define LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
