// author: agent:claude-opus-5-5. Rust standard-library sorts exported for the C++ harness.
#[no_mangle]
pub unsafe extern "C" fn rust_sort_u32(p: *mut u32, n: usize) { std::slice::from_raw_parts_mut(p, n).sort(); }
#[no_mangle]
pub unsafe extern "C" fn rust_sort_unstable_u32(p: *mut u32, n: usize) { std::slice::from_raw_parts_mut(p, n).sort_unstable(); }
#[no_mangle]
pub unsafe extern "C" fn rust_sort_u64(p: *mut u64, n: usize) { std::slice::from_raw_parts_mut(p, n).sort(); }
#[no_mangle]
pub unsafe extern "C" fn rust_sort_unstable_u64(p: *mut u64, n: usize) { std::slice::from_raw_parts_mut(p, n).sort_unstable(); }
