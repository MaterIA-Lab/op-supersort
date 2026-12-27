// C ABI wrappers over Rust sorts, for same-process timing in the C++ harness. author: agent:claude-opus-5-5
#[no_mangle]
pub extern "C" fn rust_sort_stable_u32(p: *mut u32, n: usize) { unsafe { std::slice::from_raw_parts_mut(p, n) }.sort(); }
#[no_mangle]
pub extern "C" fn rust_sort_unstable_u32(p: *mut u32, n: usize) { unsafe { std::slice::from_raw_parts_mut(p, n) }.sort_unstable(); }
#[no_mangle]
pub extern "C" fn rust_glidesort_u32(p: *mut u32, n: usize) { glidesort::sort(unsafe { std::slice::from_raw_parts_mut(p, n) }); }
