#include <ck_epoch.h>
#include <stdlib.h>

struct node { ck_epoch_entry_t entry; unsigned payload; };
static ck_epoch_t domain;
static ck_epoch_record_t records[16];
static void dispose(ck_epoch_entry_t *entry) { free(entry); }

void mixed_init(size_t node_size, unsigned threads) {
    if (sizeof(struct node) != node_size || threads > 16) abort();
    ck_epoch_init(&domain);
}

void mixed_register(unsigned id) {
    ck_epoch_register(&domain, &records[id], NULL);
}

unsigned mixed_loop(unsigned id, unsigned count, unsigned stride, unsigned interval) {
    ck_epoch_record_t *r = &records[id];
    unsigned operations = 0;
    for (unsigned i = 0; i < count; ++i) {
        ck_epoch_begin(r, NULL);
        if (stride && i % stride == 0) {
            struct node *p = malloc(sizeof *p);
            if (!p) abort();
            p->payload = i;
            ck_epoch_call(r, &p->entry, dispose);
        }
        ck_epoch_end(r, NULL);
        if (r->n_pending && ++operations >= interval) {
            operations = 0;
            ck_epoch_poll(r);
        }
    }
    return r->n_pending;
}

// Called after all workers have joined.
void mixed_drain(unsigned id, unsigned expected) {
    ck_epoch_record_t *r = &records[id];
    ck_epoch_reclaim(r);
    if (r->n_pending || r->n_dispatch != expected) abort();
    ck_epoch_unregister(r);
}
