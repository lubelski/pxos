//! Compiles the vendored mbedTLS files (third_party/mbedtls, at the
//! repository's root) and a small C shim over its EC J-PAKE, for pairing
//! (src/jpake.rs). The same files the firmware's host tests and simulator
//! build, at the version the device's ESP-IDF builds in.

use std::path::PathBuf;

fn main() {
    let here = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
    let mbedtls = here.join("../../third_party/mbedtls");
    let mut build = cc::Build::new();
    build
        .include(mbedtls.join("include"))
        .include(&mbedtls)
        .define("MBEDTLS_CONFIG_FILE", "\"pxos_mbedtls_config.h\"")
        .warnings(false)
        .file(here.join("src/jpake_shim.c"));
    for entry in std::fs::read_dir(mbedtls.join("library")).unwrap() {
        let path = entry.unwrap().path();
        if path.extension().is_some_and(|e| e == "c") {
            println!("cargo:rerun-if-changed={}", path.display());
            build.file(path);
        }
    }
    build.compile("pxos_mbedtls");
    println!("cargo:rerun-if-changed=src/jpake_shim.c");
    println!("cargo:rerun-if-changed={}", mbedtls.join("pxos_mbedtls_config.h").display());
}
