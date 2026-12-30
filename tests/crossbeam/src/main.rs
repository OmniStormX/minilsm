use crossbeam_epoch::{Collector, Owned};
use crossbeam_skiplist::SkipMap;
use std::{
    sync::{
        atomic::{AtomicUsize, Ordering},
        Barrier,
    },
    thread,
    time::Instant,
};

const N: usize = 1 << 18;
#[repr(align(64))]
struct Counter(AtomicUsize);
static FREED: [Counter; 16] = [const { Counter(AtomicUsize::new(0)) }; 16];
struct Item(u32);
impl Drop for Item {
    fn drop(&mut self) {
        FREED[self.0 as usize].0.fetch_add(1, Ordering::Relaxed);
    }
}

fn shuffle(keys: &mut [i32], seed: &mut u64) {
    for i in (1..keys.len()).rev() {
        *seed ^= *seed << 13;
        *seed ^= *seed >> 7;
        *seed ^= *seed << 17;
        keys.swap(i, *seed as usize % (i + 1));
    }
}

fn measure(op: &str, n: usize, r: usize, count: usize, run: impl Fn(usize) + Sync) {
    let ready = Barrier::new(n);
    let done = Barrier::new(n);
    let times = thread::scope(|s| {
        let workers: Vec<_> = (0..n)
            .map(|t| {
                s.spawn({
                    let (ready, done, run) = (&ready, &done, &run);
                    move || {
                        ready.wait();
                        let start = Instant::now();
                        run(t);
                        let end = Instant::now();
                        done.wait();
                        (start, end)
                    }
                })
            })
            .collect();
        workers
            .into_iter()
            .map(|h| h.join().unwrap())
            .collect::<Vec<_>>()
    });
    let dt = times
        .iter()
        .map(|p| p.1)
        .max()
        .unwrap()
        .duration_since(times.iter().map(|p| p.0).min().unwrap())
        .as_secs_f64();
    println!(
        "Crossbeam,{op},{n},{r},{count},{dt:.9},{:.4}",
        count as f64 / dt / 1e6
    );
}

fn main() {
    let r: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    let mut seed = 42 + r as u64;
    let mut keys: Vec<_> = (1..=N as i32).collect();
    for n in [1, 2, 4, 8, 16] {
        let map = SkipMap::new();
        shuffle(&mut keys, &mut seed);
        measure("insert", n, r, N, |t| {
            for i in (t..N).step_by(n) {
                let k = keys[i];
                map.insert(k, k);
            }
        });
        assert_eq!(map.len(), N);
        shuffle(&mut keys, &mut seed);
        measure("find", n, r, N, |t| {
            for i in (t..N).step_by(n) {
                assert!(map.contains_key(&keys[i]));
            }
        });
        shuffle(&mut keys, &mut seed);
        measure("erase", n, r, N, |t| {
            for i in (t..N).step_by(n) {
                assert!(map.remove(&keys[i]).is_some());
            }
        });
        assert!(keys.iter().all(|k| !map.contains_key(k)));
        let collector = Collector::new();
        measure("pin", n, r, 16 * N, |_| {
            let handle = collector.register();
            for _ in 0..16 * N / n {
                let _guard = handle.pin();
            }
        });
        for c in &FREED {
            c.0.store(0, Ordering::Relaxed);
        }
        measure("retire", n, r, 4 * N, |t| {
            let handle = collector.register();
            for _ in 0..4 * N / n {
                let guard = handle.pin();
                let p = Owned::new(Item(t as u32)).into_shared(&guard);
                // Each fresh allocation stays private and is retired exactly once.
                unsafe {
                    guard.defer_destroy(p);
                }
            }
        });
        drop(collector);
        assert_eq!(
            FREED
                .iter()
                .map(|c| c.0.load(Ordering::Relaxed))
                .sum::<usize>(),
            4 * N
        );
    }
}
