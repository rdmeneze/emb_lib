#include "emblib_assert.h"
#include <stdlib.h>
#include <string.h>

#if !defined(__STDC_NO_ATOMICS__)
#include <stdatomic.h>
#endif

static emblib_assert_handler_t assert_handler = NULL;

/*
 * Set while the handler runs, so an assert inside the handler (or in an ISR that
 * preempts it) does not recurse: the nested assert skips the report.
 *
 * Where a lock-free atomic test-and-set exists (LDREX/STREX on Cortex-M3 and up),
 * the check and the set are a single atomic step. Cores without it (Cortex-M0/M0+)
 * would need a library call that the toolchain does not provide, so they fall back
 * to a plain flag: there an assert that preempts the window between the check and
 * the set can still call the handler a second time, nested inside the first.
 */
#if !defined(__STDC_NO_ATOMICS__) && ATOMIC_BOOL_LOCK_FREE == 2
static atomic_flag in_handler = ATOMIC_FLAG_INIT;

static bool handler_enter(void) {
    return !atomic_flag_test_and_set(&in_handler);
}

static void handler_leave(void) {
    atomic_flag_clear(&in_handler);
}
#else
static volatile bool in_handler = false;

static bool handler_enter(void) {
    if (in_handler) {
        return false;
    }
    in_handler = true;
    return true;
}

static void handler_leave(void) {
    in_handler = false;
}
#endif

void emblib_assert_set_handler(emblib_assert_handler_t handler) {
    assert_handler = handler;
}

bool emblib_assert_fail(bool fatal, const char *file, uint32_t line, const char *function,
                        const char *condition) {
    const emblib_assert_info_t info = {
        .file = file,
        .function = function,
        .condition = condition,
        .line = line,
        .fatal = fatal,
    };

    if (assert_handler && handler_enter()) {
        assert_handler(&info);
        handler_leave();
    }

    if (fatal) {
        abort();
    }

    return true;
}

const char *emblib_assert_basename(const char *path) {
    if (!path) {
        return NULL;
    }

    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }

    return base;
}

bool emblib_assert_format(const emblib_assert_info_t *info, string_builder_t *sb) {
    if (!info || !sb) {
        return false;
    }

    if (info->file) {
        sb_append_str(sb, emblib_assert_basename(info->file));
        sb_append_char(sb, ':');
    }
    sb_append_uint(sb, (unsigned int) info->line);

    if (info->function) {
        sb_append_char(sb, ' ');
        sb_append_str(sb, info->function);
    }

    if (info->condition) {
        sb_append_str(sb, ": ");
        sb_append_str(sb, info->condition);
    }

    return !sb_is_truncated(sb);
}
