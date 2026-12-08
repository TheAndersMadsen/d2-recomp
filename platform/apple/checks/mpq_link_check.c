/* Native reader integration: pulls mpq.c and its zlib/bzip2 references into
 * the executable, without loading any game files or creating an archive.
 */
#include "d2r/mpq.h"
#include <stdio.h>

int main(void) {
    d2r_mpq_stack *stack = NULL;
    if (d2r_mpq_stack_create(&stack) != D2R_MPQ_OK) return 1;
    uint64_t size = 0;
    int ok = d2r_mpq_stack_count(stack) == 0 &&
        d2r_mpq_stack_size(stack, "synthetic-missing-file", &size) == D2R_MPQ_ERR_NOT_FOUND;
    d2r_mpq_stack_destroy(stack);
    if (!ok) return 1;
    puts("apple MPQ linkage: PASS (empty stack, zlib/bzip2 dependency propagation)");
    return 0;
}
