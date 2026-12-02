/* Only the mutex storage used by this payload. The retained original-kit
 * v01 object places its zero-initialized mutex at 60610000, next object at
 * 60610018: 24 bytes, 4-byte alignment. Functions forward to that same libc.
 * Host tests use the host's complete pthread.h instead. */
#ifndef NEXUS_MP3_PTHREAD_H
#define NEXUS_MP3_PTHREAD_H
typedef struct {int words[6];} pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER {{0,0,0,0,0,0}}
#endif
