#define _POSIX_C_SOURCE 200809L
#include "apple_resources.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fail(char *error, size_t capacity, const char *message) {
    if (error && capacity) snprintf(error, capacity, "%s", message);
    return 0;
}
/* Integer subtraction avoids relational comparisons between unrelated objects
 * and overflow from computing one-past-end addresses. */
static int overlaps(const void *a, size_t an, const void *b, size_t bn) {
    uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
    return x <= y ? y - x < an : x - y < bn;
}
int d2r_apple_resources_take_arena(d2r_apple_resources *r,
    d2r_memory **memory, d2r_pe_image **image, char *error, size_t n) {
    if (error && n) error[0] = 0;
    if (!r || !memory || !image)
        return fail(error, n, "Missing resource owner or transfer output");
    if (overlaps(r, sizeof *r, memory, sizeof *memory) ||
        overlaps(r, sizeof *r, image, sizeof *image) ||
        overlaps(memory, sizeof *memory, image, sizeof *image))
        return fail(error, n, "Transfer outputs must be disjoint from source and each other");
    if (*memory || *image)
        return fail(error, n, "Transfer outputs must be empty");
    if (r->owner_identity != r || r->state != D2R_APPLE_RESOURCES_PREPARED ||
        !r->memory || !r->image)
        return fail(error, n, "Transfer requires the original prepared resource owner");
    if (d2r_mem_failed(r->memory))
        return fail(error, n, "Failed arena must remain with resources for destroy retry");
    *memory = r->memory;
    *image = r->image;
    memset(r, 0, sizeof *r);
    return 1;
}
int d2r_apple_resources_destroy(d2r_apple_resources *r, char *error, size_t n) {
    if (error && n) error[0] = 0;
    if (!r) return 1;
    if (r->memory && r->owner_identity != r)
        return fail(error, n, "Only the original resource owner can destroy its arena");
    if (r->memory && d2r_mem_destroy(r->memory)) {
        r->state = D2R_APPLE_RESOURCES_CLEANUP_REQUIRED;
        return fail(error, n, "Arena release failed; resources retained for destroy retry");
    }
    /* Arena destruction frees every attached PE record, including failed loads. */
    memset(r, 0, sizeof *r);
    return 1;
}
int d2r_apple_resources_prepare(d2r_apple_resources *r, const char *root,
    d2r_apple_resources_verify verify, void *user, char *error, size_t n) {
    if (error && n) error[0] = 0;
    if (!r || !root || !*root || !verify)
        return fail(error, n, "Missing resource owner, root or PE identity verifier");
    if (r->state != D2R_APPLE_RESOURCES_EMPTY || r->memory || r->image || r->owner_identity)
        return fail(error, n, "Destroy existing resources before prepare");
    if (!d2r_apple_assets_scan(root, &r->assets, error, n)) return 0;
    size_t length = strlen(root);
    if (length > SIZE_MAX - sizeof "/Game.exe")
        return fail(error, n, "Game folder path is too long");
    char *path = malloc(length + sizeof "/Game.exe");
    if (!path) return fail(error, n, "Out of memory for PE path");
    memcpy(path, root, length);
    memcpy(path + length, "/Game.exe", sizeof "/Game.exe");
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    free(path);
    if (fd < 0) return fail(error, n, "Cannot open Game.exe");
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        (uint64_t)st.st_size > D2R_APPLE_RESOURCE_PE_LIMIT) {
        close(fd);
        return fail(error, n, "Game.exe must be a regular file of 1..64 MiB");
    }
    size_t size = (size_t)st.st_size;
    unsigned char *bytes = malloc(size);
    if (!bytes) { close(fd); return fail(error, n, "Out of memory for PE bytes"); }
    size_t offset = 0;
    while (offset < size) {
        ssize_t got = read(fd, bytes + offset, size - offset);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        offset += (size_t)got;
    }
    unsigned char extra;
    ssize_t tail;
    do { tail = read(fd, &extra, 1); } while (tail < 0 && errno == EINTR);
    int closed = close(fd);
    if (offset != size || tail != 0 || closed) {
        free(bytes); return fail(error, n, "Cannot read a complete stable Game.exe");
    }
    if (verify(bytes, size, user, error, n) != 1) {
        free(bytes);
        if (!error || !n || !error[0]) fail(error, n, "PE identity verification failed");
        return 0;
    }
    if (error && n) error[0] = 0;
    r->memory = d2r_mem_reserve();
    if (!r->memory) { free(bytes); return fail(error, n, "Cannot reserve 4-GiB arena"); }
    r->owner_identity = r;
    r->state = D2R_APPLE_RESOURCES_CLEANUP_REQUIRED;
    int loaded = d2r_pe_load(r->memory, bytes, (uint32_t)size, 0, &r->image);
    free(bytes);
    if (loaded) {
        fail(error, n, d2r_pe_last_error());
        /* Preserve the loader diagnostic unless destruction itself fails. */
        if (!d2r_apple_resources_destroy(r, NULL, 0))
            fail(error, n, "PE load failed; arena retained for destroy retry");
        return 0;
    }
    r->state = D2R_APPLE_RESOURCES_PREPARED;
    return 1;
}
