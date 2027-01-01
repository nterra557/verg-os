fn main() {
    println!("cargo:rerun-if-changed=proto/backup.proto");
    prost_build::compile_protos(&["proto/backup.proto"], &["proto"]).expect("the history's format");
}
