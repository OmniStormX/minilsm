#include <ck_epoch.h>
#include <stdlib.h>

static ck_epoch_t domain;
static ck_epoch_record_t records[8];

void ck_setup(void) {
    ck_epoch_init(&domain);
}

void ck_prepare(unsigned id) {
    ck_epoch_register(&domain, &records[id], NULL);
}

void ck_run(unsigned id, unsigned count) {
    ck_epoch_record_t *r = &records[id];
    for (unsigned i = 1; i <= count; ++i) {
        ck_epoch_begin(r, NULL);
        ck_epoch_end(r, NULL);
        if (i % 128 == 0) ck_epoch_poll(r);
    }
}

void ck_finish(unsigned id) {
    ck_epoch_unregister(&records[id]);
}
