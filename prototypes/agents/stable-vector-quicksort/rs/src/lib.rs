// Rust standard library stable sort (driftsort in 1.97) on SoA u32 key/value pairs.
#[no_mangle]
pub extern "C" fn rust_stable_kv(k: *mut u32, v: *mut u32, n: usize) {
    let ks = unsafe { std::slice::from_raw_parts_mut(k, n) };
    let vs = unsafe { std::slice::from_raw_parts_mut(v, n) };
    let mut p: Vec<(u32, u32)> = ks.iter().zip(vs.iter()).map(|(&a, &b)| (a, b)).collect();
    p.sort_by_key(|x| x.0);
    for (i, x) in p.iter().enumerate() { ks[i] = x.0; vs[i] = x.1; }
}
// Packed (key<<32 | index) unstable sort (ipnsort) plus gather: an alternative stable route.
#[no_mangle]
pub extern "C" fn rust_tag_unstable_kv(k: *mut u32, v: *mut u32, n: usize) {
    let ks = unsafe { std::slice::from_raw_parts_mut(k, n) };
    let vs = unsafe { std::slice::from_raw_parts_mut(v, n) };
    let mut t: Vec<u64> = ks.iter().enumerate().map(|(i, &a)| ((a as u64) << 32) | i as u64).collect();
    t.sort_unstable();
    let old: Vec<u32> = vs.to_vec();
    for (i, x) in t.iter().enumerate() { ks[i] = (x >> 32) as u32; vs[i] = old[(*x as u32) as usize]; }
}
