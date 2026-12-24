/*
 *  Copyright (c) 2010 The WebM project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VPX_VP8_COMMON_THREADING_H_
#define VPX_VP8_COMMON_THREADING_H_

#include "./vpx_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#if CONFIG_OS_SUPPORT && CONFIG_MULTITHREAD

#if defined(_WIN32) && !HAVE_PTHREAD_H
/* Win32 */
#include <windows.h>
#else
/* pthreads */
#ifdef __APPLE__
#include <mach/mach_init.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <time.h>
#include <unistd.h>
#else
#include <semaphore.h>
#endif
#endif

/* Synchronization macros: Win32 and Pthreads */
#if defined(_WIN32) && !HAVE_PTHREAD_H
#define vp8_sem_t HANDLE
#define vp8_sem_init(sem, pshared, value) \
  (int)((*sem = CreateSemaphore(NULL, value, 32768, NULL)) == NULL)
#define vp8_sem_wait(sem) \
  (int)(WAIT_OBJECT_0 != WaitForSingleObject(*sem, INFINITE))
#define vp8_sem_post(sem) ReleaseSemaphore(*sem, 1, NULL)
#define vp8_sem_destroy(sem) \
  if (*sem) ((int)(CloseHandle(*sem)) == TRUE)
#define thread_sleep(nms) Sleep(nms)

#else

#ifdef __APPLE__
#define vp8_sem_t semaphore_t
#define vp8_sem_init(sem, pshared, value) \
  semaphore_create(mach_task_self(), sem, SYNC_POLICY_FIFO, value)
#define vp8_sem_wait(sem) semaphore_wait(*sem)
#define vp8_sem_post(sem) semaphore_signal(*sem)
#define vp8_sem_destroy(sem) semaphore_destroy(mach_task_self(), *sem)
#else
#include <errno.h>
#include <unistd.h>
#include <sched.h>
#define vp8_sem_t sem_t
#define vp8_sem_init sem_init
static INLINE int vp8_sem_wait(vp8_sem_t *sem) {
  int ret;
  while ((ret = sem_wait(sem)) == -1 && errno == EINTR) {
  }
  return ret;
}
#define vp8_sem_post sem_post
#define vp8_sem_destroy sem_destroy
#endif /* __APPLE__ */
/* Not Windows. Assume pthreads */

/* thread_sleep implementation: yield unless Linux/Unix. */
#if defined(__unix__) || defined(__APPLE__)
#define thread_sleep(nms)
/* {struct timespec ts;ts.tv_sec=0;
    ts.tv_nsec = 1000*nms;nanosleep(&ts, NULL);} */
#else
#define thread_sleep(nms) sched_yield();
#endif /* __unix__ || __APPLE__ */

#endif

#if VPX_ARCH_X86 || VPX_ARCH_X86_64
#include "vpx_ports/x86.h"
#else
#define x86_pause_hint()
#endif

#include "vpx_util/vpx_atomics.h"

static INLINE void vp8_atomic_spin_wait(
    int mb_col, const vpx_atomic_int *last_row_current_mb_col,
    const int nsync) {
  while (mb_col > (vpx_atomic_load_acquire(last_row_current_mb_col) - nsync)) {
    x86_pause_hint();
    thread_sleep(0);
  }
}

/* What an encoder thread waits on until the row above, which another thread
 * encodes, is far enough ahead. Spinning for that costs more than encoding, and
 * when other work needs the cores, the spinning threads keep them from the
 * thread they wait for.
 */
typedef struct {
  vp8_sem_t sem;
  /* The position the thread sleeps for, or 0. Only for atomic operations. */
  int need;
} VP8_ROW_WAITER;

/* Returns once |above|, the position in the row above, is mb_col + nsync.
 * |last| is the position that a finished row has.
 */
static INLINE void vp8_row_wait(VP8_ROW_WAITER *waiter, int mb_col,
                                const vpx_atomic_int *above, int nsync,
                                int last) {
  const int enough = mb_col + nsync;
  /* When it sleeps, let the other thread get further ahead, or this one soon
   * sleeps again. */
  const int need = enough + 2 * nsync < last ? enough + 2 * nsync : last;
  int i;
  for (i = 0; i < 64; ++i) {
    if (vpx_atomic_load_acquire(above) >= enough) return;
    x86_pause_hint();
  }
  do {
    /* The four accesses here and in vp8_row_post() have one order, so either
     * this thread sees the new position or the other one sees |need|. */
    __atomic_store_n(&waiter->need, need, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&above->value, __ATOMIC_SEQ_CST) >= need &&
        __atomic_exchange_n(&waiter->need, 0, __ATOMIC_SEQ_CST) != 0) {
      return;
    }
    /* The other thread set |need| to 0, or will, and then posts once. */
    vp8_sem_wait(&waiter->sem);
    /* It may have done that for the row before, if it was held up between the
     * two accesses in vp8_row_post(), so look at this row again. */
  } while (vpx_atomic_load_acquire(above) < enough);
}

/* Sets the position in |row|, and wakes the thread that encodes the row below
 * if it sleeps for that.
 */
static INLINE void vp8_row_post(VP8_ROW_WAITER *below, vpx_atomic_int *row,
                                int position) {
  int need;
  __atomic_store_n(&row->value, position, __ATOMIC_SEQ_CST);
  need = __atomic_load_n(&below->need, __ATOMIC_SEQ_CST);
  if (need != 0 && position >= need &&
      __atomic_exchange_n(&below->need, 0, __ATOMIC_SEQ_CST) != 0) {
    vp8_sem_post(&below->sem);
  }
}

#endif /* CONFIG_OS_SUPPORT && CONFIG_MULTITHREAD */

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // VPX_VP8_COMMON_THREADING_H_
