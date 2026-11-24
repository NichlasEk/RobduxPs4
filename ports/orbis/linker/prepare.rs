include!("../../../patches/apply.rs");

fn main() {
    let args: Vec<_> = std::env::args_os().collect();
    assert_eq!(args.len(), 3, "prepare-linker SOURCE_ROOT OUTPUT_DIRECTORY");
    let root = std::path::Path::new(&args[1]);
    let output = std::path::Path::new(&args[2]);
    let upstream = output.with_extension("upstream");
    patched_overlay(
        &root.join("third_party/mcpelauncher-linker"),
        "bionic",
        &upstream,
        &root.join("patches"),
        &["0001-map-engine-text-read-only", "0005-parse-relr-dynamic-tags", "0006-link-guest-arch-objects"],
    );
    patched_overlay(
        &upstream,
        "",
        output,
        &root.join("ports/orbis/linker/patches"),
        &["0001-orbis-host", "0002-orbis-fragment-range", "0003-orbis-loader-lock", "0004-reject-native-tls", "0005-orbis-library-identity", "0006-orbis-archive-snapshot"],
    );
}
