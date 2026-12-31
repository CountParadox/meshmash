/* Flite's memory: every block is known, so whatever an utterance took is given
 * back even when it ran out of memory half way. */
#pragma once
#include <stddef.h>
int say_mem_mark(void);
void say_mem_release(int mark);   /* everything allocated since */
void say_no_memory(void);         /* doesn't return */
