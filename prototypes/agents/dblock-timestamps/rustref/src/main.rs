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
