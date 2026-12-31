use crossbeam_skiplist::SkipMap;
use std::{sync::Barrier, thread, time::Instant};

const N: usize = 1 << 16;
type Map = SkipMap<i32, i32>;

fn draw(state: &mut u64) -> u32 {
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    *state as u32
}

#[derive(Default)]
struct Stats {
    inserts: usize,
    erases: usize,
    hits: usize,
}

fn measure(name: &str, n: usize, work: impl Fn(usize) -> Stats + Sync) -> Stats {
    let ready = Barrier::new(n);
    let done = Barrier::new(n);
    let worker = |t| {
        drop(crossbeam_epoch::pin());
        ready.wait();
        let start = Instant::now();
        let stats = work(t);
        let end = Instant::now();
        done.wait();
        (start, end, stats)
    };
    let results = thread::scope(|s| {
        let workers: Vec<_> = (0..n).map(|t| s.spawn(move || worker(t))).collect();
        workers.into_iter().map(|h| h.join().unwrap()).collect::<Vec<_>>()
    });
    let start = results.iter().map(|r| r.0).min().unwrap();
    let end = results.iter().map(|r| r.1).max().unwrap();
    let seconds = (end - start).as_secs_f64();
    let mut total = Stats::default();
    for (_, _, s) in results {
        total.inserts += s.inserts;
        total.erases += s.erases;
        total.hits += s.hits;
    }
    let ops = n * N;
    println!("{name},{n},{ops},{seconds:.9},{:.4},{},{},{}",
        ops as f64 / seconds / 1e6, total.inserts, total.erases, total.hits);
    total
}

fn shared_keys(n: usize, keys: &[i32]) {
    let map_ref = &Map::new();
    // Each attempt on a given key has a distinct value, including the second pass.
    let insert = |base: i32| move |t: usize| {
        let id = base + t as i32;
        let mut s = Stats::default();
        for &k in keys {
            s.inserts += (*map_ref.get_or_insert(2 * k, id).value() == id) as usize;
        }
        s
    };
    let lookup = |offset| move |_| {
        let mut s = Stats::default();
        for &k in keys {
            s.hits += map_ref.contains_key(&(2 * k + offset)) as usize;
        }
        s
    };
    let erase = |offset| move |_| {
        let mut s = Stats::default();
        for &k in keys {
            s.erases += map_ref.get(&(2 * k + offset)).is_some_and(|entry| entry.remove()) as usize;
        }
        s
    };
    assert_eq!(measure("insert", n, insert(0)).inserts, N);
    assert_eq!(measure("insert_duplicate", n, insert(n as i32)).inserts, 0);
    assert_eq!(measure("contains_hit", n, lookup(0)).hits, n * N);
    assert_eq!(measure("contains_miss", n, lookup(1)).hits, 0);
    assert_eq!(measure("erase_missing", n, erase(1)).erases, 0);
    assert_eq!(measure("erase", n, erase(0)).erases, N);
    assert_eq!(lookup(0)(0).hits, 0);
}

fn mixed(n: usize, range: u32, reads: u32, mut seed: u64) {
    let map = Map::new();
    let requests: Vec<_> = (0..n * N).map(|_| draw(&mut seed)).collect();
    let name = format!("read{reads}_keys{range}");
    let total = measure(&name, n, |t| {
        let mut s = Stats::default();
        let mut id = (t * N) as i32;
        for &request in &requests[t * N..(t + 1) * N] {
            let k = 1 + ((request >> 16) % range) as i32;
            let op = (request & 0xffff) % 100;
            if op < reads {
                s.hits += map.contains_key(&k) as usize;
            } else if op < reads + (100 - reads) / 2 {
                id += 1;
                s.inserts += (*map.get_or_insert(k, id).value() == id) as usize;
            } else {
                s.erases += map.get(&k).is_some_and(|entry| entry.remove()) as usize;
            }
        }
        s
    });
    let mut remaining = 0;
    for k in 1..=range as i32 {
        let present = map.contains_key(&k);
        assert_eq!(map.get(&k).is_some_and(|entry| entry.remove()), present);
        assert!(!map.contains_key(&k));
        remaining += present as usize;
    }
    assert_eq!(total.inserts, total.erases + remaining);
}

fn main() {
    let seed = 42 + std::env::args().nth(1).unwrap().parse::<u64>().unwrap();
    let mut state = seed;
    let mut keys: Vec<_> = (1..=N as i32).collect();
    for i in (1..N).rev() {
        keys.swap(i, draw(&mut state) as usize % (i + 1));
    }
    println!("operation,threads,operations,seconds,Mops_s,inserts,erases,hits");
    for n in [1, 2, 4, 8, 16] {
        shared_keys(n, &keys);
        for reads in [90, 50, 10] {
            for range in [1, 64, 4096] {
                mixed(n, range, reads, seed);
            }
        }
    }
}
