// Copyright (c) 2023, Ruan Kunliang.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

mod hash;
mod pbf;

pub use pbf::{
    best_way_const, new_bloom_filter, new_pbf, restore_pbf, BloomFilter, PageBloomFilter,
};

#[macro_export]
macro_rules! new_bloom_filter_fast {
    ($item:expr, $fpr:expr) => {
        $crate::PageBloomFilter::<{ $crate::best_way_const($fpr) }>::from_estimate($item, $fpr)
    };
}

#[test]
fn test_hash() {
    for line in include_str!("../tests/data/hash128.txt").lines() {
        let fields: Vec<_> = line.split_whitespace().collect();
        let mut key = Vec::new();
        if fields[0] != "-" {
            for i in (0..fields[0].len()).step_by(2) {
                key.push(u8::from_str_radix(&fields[0][i..i + 2], 16).unwrap());
            }
        }
        let expected = [
            u64::from_str_radix(fields[1], 16).unwrap(),
            u64::from_str_radix(fields[2], 16).unwrap(),
        ];
        assert_eq!(hash::hash128(&key), expected, "key {}", fields[0]);
    }
}

#[test]
fn test_new() {
    let bf = pbf::new_bloom_filter(500, 0.01);
    assert!(bf.valid());
    assert_eq!(7, bf.get_way());
    assert_eq!(7, bf.get_page_level());
    assert_eq!(640, bf.get_data().len());
}

#[test]
fn test_new_small() {
    let bf = pbf::new_bloom_filter(1, 0.1);
    assert!(bf.valid());
    assert_eq!(4, bf.get_way());
    assert_eq!(6, bf.get_page_level());
    assert_eq!(1, bf.get_page_num());
    assert_eq!(64, bf.get_data().len());
}

#[test]
#[should_panic(expected = "too many items")]
fn test_oversized_estimate() {
    let _ = pbf::new_bloom_filter(usize::MAX, 0.01);
}

#[test]
#[should_panic(expected = "pageNum should be in [1, 1 << 18)")]
fn test_page_num_limit() {
    let _ = pbf::PageBloomFilter::<4>::new(6, 1 << 18);
}

#[test]
fn test_stable_bitmap_layout() {
    let mut bf = pbf::new_bloom_filter(1, 0.01);
    let keys: &[&[u8]] = &[
        b"alpha",
        "中文键".as_bytes(),
        b"",
        &[0x00, 0x01, 0x02, 0x03, 0xff],
    ];
    for key in keys {
        assert!(bf.set(key));
    }

    let hex = "0000000010000000000000004000000000000000000000100100000000010000\
         0000000200000000000000000000040000000000040000008040000000000000\
         0000004000004180020000002000000000000100080080000000800000000010\
         0000000080000000000000000000410000800040000000800000000000002000";
    let expected: Vec<u8> = hex
        .as_bytes()
        .chunks_exact(2)
        .map(|pair| {
            let digits = std::str::from_utf8(pair).unwrap();
            u8::from_str_radix(digits, 16).unwrap()
        })
        .collect();
    assert_eq!(expected.as_slice(), bf.get_data());
}

#[test]
fn test_new_fast() {
    let bf = new_bloom_filter_fast!(500, 0.01);
    assert_eq!(7, bf.get_way());
    assert_eq!(7, bf.get_page_level());
    assert_eq!(640, bf.get_data().len());
}

#[test]
fn test_operate() {
    let _doit = |way: u8| {
        let mut bf = pbf::new_pbf(way, 7, 3);
        for i in 0..200 {
            assert!(bf.set(&(i as u64).to_le_bytes()));
        }
        for i in 0..200 {
            assert!(bf.test(&(i as u64).to_le_bytes()));
        }
        for i in 200..400 {
            assert!(!bf.test(&(i as u64).to_le_bytes()));
        }
    };
    for i in 4..9 {
        _doit(i as u8);
    }
}

#[test]
fn test_clear_resets_unique_cnt() {
    let mut bf = pbf::new_pbf(4, 7, 3);
    let key = (123_u64).to_le_bytes();
    assert!(bf.set(&key));
    assert_eq!(1, bf.get_unique_cnt());
    assert!(bf.test(&key));

    bf.clear();

    assert_eq!(0, bf.get_unique_cnt());
    assert!(!bf.test(&key));
}

#[test]
#[ignore]
fn benchmark() {
    let n = 1000000_usize;
    let mut bf = pbf::new_bloom_filter(n, 0.01);

    let set = std::time::Instant::now();
    for i in 0..(n / 2) {
        bf.set(&(i as u64).to_le_bytes());
    }
    println!(
        "pbf-set: {:.2}ns/op",
        (set.elapsed().as_nanos() as u64) as f64 / (n / 2) as f64
    );

    let test = std::time::Instant::now();
    for i in 0..n {
        bf.test(&(i as u64).to_le_bytes());
    }
    println!(
        "pbf-test: {:.2}ns/op",
        (test.elapsed().as_nanos() as u64) as f64 / n as f64
    );

    let mut fast = new_bloom_filter_fast!(n, 0.01);

    let set = std::time::Instant::now();
    for i in 0..(n / 2) {
        fast.set(&(i as u64).to_le_bytes());
    }
    println!(
        "pbf-fast-set: {:.2}ns/op",
        (set.elapsed().as_nanos() as u64) as f64 / (n / 2) as f64
    );

    let test = std::time::Instant::now();
    for i in 0..n {
        fast.test(&(i as u64).to_le_bytes());
    }
    println!(
        "pbf-fast-test: {:.2}ns/op",
        (test.elapsed().as_nanos() as u64) as f64 / n as f64
    );
}
