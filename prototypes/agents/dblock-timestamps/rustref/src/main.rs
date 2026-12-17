use std::time::Instant;
fn splitmix(s: &mut u64) -> u64 { *s = s.wrapping_add(0x9E3779B97F4A7C15); let mut z = *s;
  z = (z ^ (z >> 30)).wrapping_mul(0xBF58476D1CE4E5B9); z = (z ^ (z >> 27)).wrapping_mul(0x94D049BB133111EB); z ^ (z >> 31) }
fn gen(s: &mut u64, d: &str, i: u64) -> u64 { let r = splitmix(s); match d {
  "uniform" => r, "ts" => i * 1000 + (r % 100000), "ts6" => i * 1000 + (r % 1000000),
  "tsheavy" => { let r2 = splitmix(s); i * 1000 + if r % 100 == 0 { r2 % 100000000 } else { r2 % 100000 } }
  "tslate" => { let r2 = splitmix(s); i * 1000 + 100000000 - if r % 100 == 0 { r2 % 100000000 } else { r2 % 100000 } }
  "sorted95" => if r % 20 == 0 { r } else { i << 20 }, _ => panic!("dist") } }
fn main() {
  let a: Vec<String> = std::env::args().collect();
  let n: usize = a[1].parse().unwrap(); let d = &a[2]; let seed: u64 = a[3].parse().unwrap(); let reps: i32 = a[4].parse().unwrap();
  if a.len() > 5 && a[5] == "kv" { return kv(n, d, seed, reps); }
  let mut s = seed; let input: Vec<u64> = (0..n as u64).map(|i| gen(&mut s, d, i)).collect();
  let mut reference = input.clone(); reference.sort_unstable();
  let mut buf = vec![0u64; n];
  for r in -1..reps { for m in ["rust_unstable", "rust_stable"] {
    buf.copy_from_slice(&input);
    let t = Instant::now();
    if m == "rust_unstable" { buf.sort_unstable() } else { buf.sort() }
    let dt = t.elapsed().as_secs_f64();
    let ok = buf == reference;
    if r >= 0 { println!("u64,{},{},{},{},{},{:.6},{:.3},{}", n, d, seed, r, m, dt * 1e3, dt * 1e9 / n as f64, if ok {"ok"} else {"FAIL"}); }
  } }
}

fn kv(n: usize, d: &str, seed: u64, reps: i32) {
  // Same layout as hwy::K64V64 in the C++ harness: (value, key), sorted by key, value = row index.
  let mut s = seed;
  let input: Vec<(u64, u64)> = (0..n as u64).map(|i| (i, gen(&mut s, d, i))).collect();
  let mut keys: Vec<u64> = input.iter().map(|x| x.1).collect(); keys.sort_unstable();
  let mut buf = input.clone();
  for r in -1..reps { for m in ["rust_unstable", "rust_stable"] {
    buf.copy_from_slice(&input);
    let t = Instant::now();
    if m == "rust_unstable" { buf.sort_unstable_by_key(|x| x.1) } else { buf.sort_by_key(|x| x.1) }
    let dt = t.elapsed().as_secs_f64();
    // keys in order, and every (value, key) pair is an input row: value indexes the input.
    let ok = buf.iter().zip(keys.iter()).all(|(x, k)| x.1 == *k && input[x.0 as usize].1 == x.1)
      && { let mut seen = vec![false; n]; buf.iter().all(|x| { let f = !seen[x.0 as usize]; seen[x.0 as usize] = true; f }) };
    if r >= 0 { println!("kv,{},{},{},{},{},{:.6},{:.3},{}", n, d, seed, r, m, dt * 1e3, dt * 1e9 / n as f64, if ok {"ok"} else {"FAIL"}); }
  } }
}
