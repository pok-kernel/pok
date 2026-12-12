// Copyright (c) 2026 POK team
// Lower the single-thread, portless STM32 deployment to the Meson manifest.
use crate::{ident, native::schedule_values};
use spar_hir::{ComponentCategory, InstanceNode, TypedPropertyValue as Value};
use std::{fmt::Write, fs, path::Path};

pub(super) fn generate(root: &InstanceNode, parts: &[&InstanceNode], out: &Path) {
    let cpus: Vec<_> = root
        .children
        .iter()
        .filter(|n| n.category == ComponentCategory::Processor)
        .collect();
    let [cpu] = cpus.as_slice() else {
        panic!("STM32 deployment requires one processor");
    };
    assert!((1..=2).contains(&parts.len()));
    let (slots, sizes, allocation, major) = schedule_values(root, cpu, parts);
    assert!(!slots.is_empty() && slots.iter().all(|n| *n > 0 && n % 1_000_000 == 0));
    let mut yaml = String::from("target:\n  arch: arm\n  bsp: b-l475e-iot01a\npartitions:\n");
    for (p, size) in parts.iter().zip(sizes) {
        let [thread] = p.children.as_slice() else {
            panic!("STM32 partitions require one thread");
        };
        assert_eq!(thread.category, ComponentCategory::Thread);
        assert!(p.features.is_empty() && thread.features.is_empty());
        assert_eq!(size, 32768);
        let Value::List { items } = &p.typed_properties["POK::Additional_Features"] else {
            panic!("expected POK features");
        };
        let mut features = Vec::new();
        for feature in items {
            let Value::Enum { value } = feature else {
                panic!("expected POK feature name");
            };
            let name = match value.to_ascii_lowercase().as_str() {
                "console" => "console",
                "libc_stdio" | "libc_stdlib" => "libc",
                "timer" => "timer",
                "shutdown" => "shutdown",
                _ => panic!("unsupported STM32 feature: {value}"),
            };
            if !features.contains(&name) {
                features.push(name);
            }
        }
        let source = &p
            .typed_properties
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case("source_text"))
            .expect("partition Source_Text")
            .1;
        let Value::List { items } = source else {
            panic!("expected Source_Text list");
        };
        let [Value::String { value }] = items.as_slice() else {
            panic!("expected one payload source");
        };
        let name = ident(&p.name);
        let source = ident(value.strip_suffix(".c").expect("expected C payload"));
        writeln!(yaml, "  - name: {name}\n    size: {size}\n    features: [{}]\n    threads: {{count: 1, features: []}}\n    objects: [{source}.o]", features.join(", ")).unwrap();
    }
    writeln!(
        yaml,
        "kernel:\n  features: [assert]\n  scheduler:\n    major_frame: {major}ns\n    slots:"
    )
    .unwrap();
    for (duration, partition) in slots.into_iter().zip(allocation) {
        writeln!(
            yaml,
            "      - {{partition: {}, duration: {duration}ns}}",
            parts[partition].name
        )
        .unwrap();
    }
    fs::create_dir(out).unwrap();
    fs::write(out.join("config.yaml"), yaml).unwrap();
}
